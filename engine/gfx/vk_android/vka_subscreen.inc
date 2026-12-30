// PEANUTS: second-screen (sub-screen) live GPU output on a secondary Android display (e.g. AYN Thor Screen-2).
// Included by vka_present.c so it shares the present thread, V.dev/V.q, and vka_fit_rect.
// Controlled by DM_VK_SUBSCREEN=<w>x<h> (live; e.g. 854x480 for The Wonderful 101: Remastered's Wii U GamePad DRC target).
// When unset or when no secondary window is attached, every hot-path check is a single relaxed atomic load.
// When active:
//   1. vka_draw.c calls vka_sub_note_rt(serial) when a render pass renders into a colour target of <w>x<h>.
//   2. vka_draw.c suppresses draws into larger targets (the main swapchain) that sample that sub-screen serial
//      (hiding the redundant PiP overlay on Screen-1 while Screen-2 displays it full-screen).
//   3. After Screen-1's present, sub_present_one() blits the sub-screen VkImage (16:9 / source aspect fitted,
//      centered with black letterbox bars, linear filter) into Screen-2's swapchain with a non-blocking acquire
//      so Screen-2 can never stall Screen-1.

static _Atomic uint32_t g_sub_cfg_gen = UINT32_MAX;
static _Atomic uint32_t g_sub_w, g_sub_h;
static _Atomic uint64_t g_sub_serial;
static _Atomic int g_sub_active;   // 1 while Screen-2 has a live swapchain AND DM_VK_SUBSCREEN is set

static ANativeWindow *g_sub_win_new;
static uint64_t g_sub_win_gen, g_sub_win_ack;

static ANativeWindow *g_sub_win;
static VkSurfaceKHR g_sub_surf;
static VkSwapchainKHR g_sub_swap;
static VkExtent2D g_sub_ext;
static VkImage g_sub_simg[MAXIMG];
static VkSemaphore g_sub_sdone[MAXIMG];
static uint32_t g_sub_nimg;
static int g_sub_recreate;
static struct { VkCommandBuffer cb; VkFence fence; VkSemaphore acq; vka_img *held; } g_sub_fr[2];
static unsigned g_sub_fi;

// PEANUTS: 3-slot private GPU snapshot ring for single-buffered sub-screen RTs (e.g. TW101's 854x480 DRC target).
// Captured on vk-replay inside vka_present_fill() strictly between Frame N's last submit and Frame N+1's first submit,
// so vk-present always blits a completed Frame N snapshot and never races with Frame N+1 clearing/redrawing the RT.
#define SUB_SNAP_N 3
static pthread_mutex_t g_sub_snap_mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
    VkCommandPool pool;
    VkImage img[SUB_SNAP_N];
    VkDeviceMemory mem[SUB_SNAP_N];
    VkCommandBuffer cb[SUB_SNAP_N];
    VkFence fence[SUB_SNAP_N];
    uint32_t w, h;
    VkFormat fmt;
    unsigned next;
} g_sub_snap;

static void sub_snap_destroy_locked(void) {
    if (!V.dev) return;
    if (g_sub_snap.pool || g_sub_snap.img[0]) vka_queue_idle();
    for (int i = 0; i < SUB_SNAP_N; i++) {
        if (g_sub_snap.fence[i]) { vk.vkDestroyFence(V.dev, g_sub_snap.fence[i], NULL); g_sub_snap.fence[i] = VK_NULL_HANDLE; }
        if (g_sub_snap.img[i]) { vk.vkDestroyImage(V.dev, g_sub_snap.img[i], NULL); g_sub_snap.img[i] = VK_NULL_HANDLE; }
        if (g_sub_snap.mem[i]) { vk.vkFreeMemory(V.dev, g_sub_snap.mem[i], NULL); g_sub_snap.mem[i] = VK_NULL_HANDLE; }
        g_sub_snap.cb[i] = VK_NULL_HANDLE;
    }
    if (g_sub_snap.pool) { vk.vkDestroyCommandPool(V.dev, g_sub_snap.pool, NULL); g_sub_snap.pool = VK_NULL_HANDLE; }
    g_sub_snap.w = g_sub_snap.h = 0;
    g_sub_snap.fmt = VK_FORMAT_UNDEFINED;
    g_sub_snap.next = 0;
}

static int sub_snap_ensure_locked(uint32_t w, uint32_t h, VkFormat fmt) {
    if (g_sub_snap.w == w && g_sub_snap.h == h && g_sub_snap.fmt == fmt && g_sub_snap.img[0]) return 1;
    sub_snap_destroy_locked();
    VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = V.qf};
    if (vk.vkCreateCommandPool(V.dev, &pi, NULL, &g_sub_snap.pool)) { sub_snap_destroy_locked(); return 0; }
    VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = g_sub_snap.pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = SUB_SNAP_N};
    if (vk.vkAllocateCommandBuffers(V.dev, &cai, g_sub_snap.cb)) { sub_snap_destroy_locked(); return 0; }
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
    for (int i = 0; i < SUB_SNAP_N; i++) {
        VkImageCreateInfo ci = {
            VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fmt,
            .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
        VkResult r = vk.vkCreateImage(V.dev, &ci, NULL, &g_sub_snap.img[i]);
        VkMemoryRequirements mr = {0}; if (!r) vk.vkGetImageMemoryRequirements(V.dev, g_sub_snap.img[i], &mr);
        VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
            .memoryTypeIndex = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0)};
        if (!r && mai.memoryTypeIndex == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (!r) r = vk.vkAllocateMemory(V.dev, &mai, NULL, &g_sub_snap.mem[i]);
        if (!r) r = vk.vkBindImageMemory(V.dev, g_sub_snap.img[i], g_sub_snap.mem[i], 0);
        if (!r) r = vk.vkCreateFence(V.dev, &fi, NULL, &g_sub_snap.fence[i]);
        if (r) { sub_snap_destroy_locked(); return 0; }
    }
    g_sub_snap.w = w; g_sub_snap.h = h; g_sub_snap.fmt = fmt;
    return 1;
}

static int sub_capture_snapshot(void) {
    if (!vka_sub_active() || vka_hung()) return -1;
    uint64_t ser = atomic_load_explicit(&g_sub_serial, memory_order_relaxed);
    if (!ser) return -1;
    vka_img *im = vka_tex_acquire(ser);
    if (!im || !im->inited || im->aspect != VK_IMAGE_ASPECT_COLOR_BIT || im->samples != 1) { vka_tex_drop(im); return -1; }

    pthread_mutex_lock(&g_sub_snap_mu);
    if (!sub_snap_ensure_locked(im->w, im->h, im->f.vk)) {
        pthread_mutex_unlock(&g_sub_snap_mu); vka_tex_drop(im); return -1;
    }
    int slot = (int)(g_sub_snap.next++ % SUB_SNAP_N);
    if (vk.vkWaitForFences(V.dev, 1, &g_sub_snap.fence[slot], VK_TRUE, 5000000ull) != VK_SUCCESS) {
        pthread_mutex_unlock(&g_sub_snap_mu); vka_tex_drop(im); return -1;
    }
    vk.vkResetFences(V.dev, 1, &g_sub_snap.fence[slot]);
    VkCommandBuffer cb = g_sub_snap.cb[slot];
    vk.vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vk.vkBeginCommandBuffer(cb, &bi);
    vka_barrier(cb);
    vka_img_barrier(cb, g_sub_snap.img[slot], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy cp = {
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
        {im->w, im->h, 1},
    };
    vk.vkCmdCopyImage(cb, im->img, VK_IMAGE_LAYOUT_GENERAL, g_sub_snap.img[slot], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    vka_img_barrier(cb, g_sub_snap.img[slot], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vka_barrier(cb);
    vk.vkEndCommandBuffer(cb);

    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
    pthread_mutex_lock(&V.qmu);
    VkResult r = vka_hung() ? VK_ERROR_DEVICE_LOST : vk.vkQueueSubmit(V.q, 1, &si, g_sub_snap.fence[slot]);
    pthread_mutex_unlock(&V.qmu);
    pthread_mutex_unlock(&g_sub_snap_mu);
    vka_tex_drop(im);
    return r ? -1 : slot;
}

static void sub_cfg_refresh(void) {
    uint32_t g = atomic_load_explicit(&vka_env_gen, memory_order_relaxed);
    if (g == atomic_load_explicit(&g_sub_cfg_gen, memory_order_relaxed)) return;
    atomic_store_explicit(&g_sub_cfg_gen, g, memory_order_relaxed);
    char b[64]; unsigned a = 0, c = 0;
    if (vka_env_str("DM_VK_SUBSCREEN", b, sizeof b) && sscanf(b, "%ux%u", &a, &c) == 2 && a > 0 && c > 0) {
        atomic_store_explicit(&g_sub_w, a, memory_order_relaxed);
        atomic_store_explicit(&g_sub_h, c, memory_order_relaxed);
    } else {
        atomic_store_explicit(&g_sub_w, 0, memory_order_relaxed);
        atomic_store_explicit(&g_sub_h, 0, memory_order_relaxed);
    }
}

int vka_sub_match_size(uint32_t w, uint32_t h) {
    sub_cfg_refresh();
    uint32_t sw = atomic_load_explicit(&g_sub_w, memory_order_relaxed);
    return sw && w == sw && h == atomic_load_explicit(&g_sub_h, memory_order_relaxed);
}

void vka_sub_note_rt(uint64_t serial) {
    if (serial) atomic_store_explicit(&g_sub_serial, serial, memory_order_relaxed);
}

int vka_sub_active(void) {
    return atomic_load_explicit(&g_sub_active, memory_order_relaxed);
}

uint64_t vka_sub_serial(void) {
    return atomic_load_explicit(&g_sub_serial, memory_order_relaxed);
}

void vka_sub_size(uint32_t *w, uint32_t *h) {
    if (w) *w = atomic_load_explicit(&g_sub_w, memory_order_relaxed);
    if (h) *h = atomic_load_explicit(&g_sub_h, memory_order_relaxed);
}

void nxhost_set_sub_window(ANativeWindow *w) {
    if (w) ANativeWindow_acquire(w);
    pthread_mutex_lock(&g_pmu);
    if (g_sub_win_new) ANativeWindow_release(g_sub_win_new);
    g_sub_win_new = w;
    uint64_t gen = ++g_sub_win_gen;
    pthread_cond_broadcast(&g_pcv);
    if (!w && g_thread_up) {
        struct timespec dl; clock_gettime(CLOCK_REALTIME, &dl); dl.tv_sec += 2;
        while (g_sub_win_ack < gen)
            if (pthread_cond_timedwait(&g_pcv, &g_pmu, &dl)) { VRED("subscreen: present thread did not release window within 2 s"); break; }
    }
    pthread_mutex_unlock(&g_pmu);
    VLOG("subscreen: window %p%s", (void *)w, w ? "" : " (gone)");
}

static void sub_swap_destroy(int surface_too) {
    atomic_store_explicit(&g_sub_active, 0, memory_order_relaxed);
    if (!V.dev) return;
    if (g_sub_swap || (surface_too && g_sub_surf)) vka_queue_idle();
    for (int i = 0; i < 2; i++) if (g_sub_fr[i].held) { vka_tex_drop(g_sub_fr[i].held); g_sub_fr[i].held = NULL; }
    for (uint32_t i = 0; i < g_sub_nimg; i++) {
        if (g_sub_sdone[i]) { vk.vkDestroySemaphore(V.dev, g_sub_sdone[i], NULL); g_sub_sdone[i] = VK_NULL_HANDLE; }
    }
    g_sub_nimg = 0;
    if (g_sub_swap) { vk.vkDestroySwapchainKHR(V.dev, g_sub_swap, NULL); g_sub_swap = VK_NULL_HANDLE; }
    if (surface_too) {
        pthread_mutex_lock(&g_sub_snap_mu);
        sub_snap_destroy_locked();
        pthread_mutex_unlock(&g_sub_snap_mu);
    }
    if (surface_too && g_sub_surf) { vk.vkDestroySurfaceKHR(V.inst, g_sub_surf, NULL); g_sub_surf = VK_NULL_HANDLE; }
}

static int sub_swap_create(void) {
    VkSurfaceCapabilitiesKHR caps;
    VkResult r = vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(V.pd, g_sub_surf, &caps);
    if (r) { VRED("subscreen: surface capabilities %d", r); return 0; }
    uint32_t nf = 0; vk.vkGetPhysicalDeviceSurfaceFormatsKHR(V.pd, g_sub_surf, &nf, NULL);
    VkSurfaceFormatKHR fs[64]; if (nf > 64) nf = 64; vk.vkGetPhysicalDeviceSurfaceFormatsKHR(V.pd, g_sub_surf, &nf, fs);
    VkSurfaceFormatKHR pick = nf ? fs[0] : (VkSurfaceFormatKHR){VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    for (int pass = 0; pass < 2; pass++) for (uint32_t i = 0; i < nf; i++)
        if (fs[i].format == (pass ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM) && fs[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { pick = fs[i]; pass = 2; break; }
    VkSurfaceTransformFlagBitsKHR pre = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
        ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;
    int ww = ANativeWindow_getWidth(g_sub_win), wh = ANativeWindow_getHeight(g_sub_win);
    VkExtent2D ext = (ww > 0 && wh > 0) ? (VkExtent2D){(uint32_t)ww, (uint32_t)wh} : caps.currentExtent;
    if (!ext.width || !ext.height || ext.width == UINT32_MAX) return 0;
    uint32_t n = caps.minImageCount < 3 ? 3 : caps.minImageCount;
    if (caps.maxImageCount && n > caps.maxImageCount) n = caps.maxImageCount;
    if (n > MAXIMG) n = MAXIMG;
    VkCompositeAlphaFlagBitsKHR ca = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR :
        (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) ? VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR :
        (VkCompositeAlphaFlagBitsKHR)(caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha);
    VkSwapchainKHR old = g_sub_swap;
    VkSwapchainCreateInfoKHR ci = {
        VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = g_sub_surf, .minImageCount = n,
        .imageFormat = pick.format, .imageColorSpace = pick.colorSpace, .imageExtent = ext,
        .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = pre, .compositeAlpha = ca,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE, .oldSwapchain = old,
    };
    if (old) vka_queue_idle();
    VkSwapchainKHR sw; r = vk.vkCreateSwapchainKHR(V.dev, &ci, NULL, &sw);
    if (old) {
        for (uint32_t i = 0; i < g_sub_nimg; i++) { vk.vkDestroySemaphore(V.dev, g_sub_sdone[i], NULL); g_sub_sdone[i] = VK_NULL_HANDLE; }
        g_sub_nimg = 0; vk.vkDestroySwapchainKHR(V.dev, old, NULL); g_sub_swap = VK_NULL_HANDLE;
    }
    if (r) { VRED("subscreen: vkCreateSwapchainKHR %ux%u: %d", ext.width, ext.height, r); return 0; }
    g_sub_swap = sw; g_sub_ext = ext; g_sub_recreate = 0;
    g_sub_nimg = MAXIMG; vk.vkGetSwapchainImagesKHR(V.dev, sw, &g_sub_nimg, g_sub_simg);
    VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (uint32_t i = 0; i < g_sub_nimg; i++) vk.vkCreateSemaphore(V.dev, &sci, NULL, &g_sub_sdone[i]);
    sub_cfg_refresh();
    atomic_store_explicit(&g_sub_active, atomic_load_explicit(&g_sub_w, memory_order_relaxed) != 0, memory_order_relaxed);
    VLOG("subscreen: swapchain %ux%u, %u images, format %d, transform %#x (surface %#x)", ext.width, ext.height, g_sub_nimg, pick.format, pre, caps.currentTransform);
    return 1;
}

static void sub_window_take(void) {   // g_pmu held
    ANativeWindow *w = g_sub_win_new; uint64_t gen = g_sub_win_gen; g_sub_win_new = NULL;
    pthread_mutex_unlock(&g_pmu);
    sub_swap_destroy(1);
    if (g_sub_win) ANativeWindow_release(g_sub_win);
    g_sub_win = w;
    if (w && V.has_android_surface) {
        VkAndroidSurfaceCreateInfoKHR si = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, .window = w};
        VkResult r = vk.vkCreateAndroidSurfaceKHR(V.inst, &si, NULL, &g_sub_surf); VkBool32 ok = VK_FALSE;
        if (!r) vk.vkGetPhysicalDeviceSurfaceSupportKHR(V.pd, V.qf, g_sub_surf, &ok);
        if (r || !ok) {
            VRED("subscreen: surface on window %p: %d, present support %d", (void *)w, r, ok);
            if (!r) vk.vkDestroySurfaceKHR(V.inst, g_sub_surf, NULL);
            g_sub_surf = VK_NULL_HANDLE;
        } else {
            sub_swap_create();
        }
    }
    pthread_mutex_lock(&g_pmu);
    g_sub_win_ack = gen; pthread_cond_broadcast(&g_pcv);
}

static void sub_present_one(int snap_slot) {
    if (!g_sub_surf || vka_hung()) return;
    sub_cfg_refresh();
    int want = atomic_load_explicit(&g_sub_w, memory_order_relaxed) != 0;
    atomic_store_explicit(&g_sub_active, want && g_sub_swap != VK_NULL_HANDLE, memory_order_relaxed);
    if (!want) return;
    if (!g_sub_swap || g_sub_recreate) {
        if (g_sub_swap) sub_swap_destroy(0);
        if (!sub_swap_create()) return;
    }
    int use_snap = snap_slot >= 0 && snap_slot < SUB_SNAP_N;
    vka_img *im = NULL;
    if (!use_snap) {
        uint64_t ser = atomic_load_explicit(&g_sub_serial, memory_order_relaxed);
        if (!ser) return;
        im = vka_tex_acquire(ser);
        if (!im || !im->inited || im->aspect != VK_IMAGE_ASPECT_COLOR_BIT || im->samples != 1) { vka_tex_drop(im); return; }
    }

    unsigned k = g_sub_fi++ & 1u;
    if (!g_sub_fr[k].cb) {
        if (!g_ppool) {
            VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = V.qf};
            vk.vkCreateCommandPool(V.dev, &pi, NULL, &g_ppool);
        }
        VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = g_ppool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
        VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vk.vkAllocateCommandBuffers(V.dev, &ai, &g_sub_fr[k].cb);
        vk.vkCreateFence(V.dev, &fi, NULL, &g_sub_fr[k].fence);
        vk.vkCreateSemaphore(V.dev, &sci, NULL, &g_sub_fr[k].acq);
    }
    if (vk.vkWaitForFences(V.dev, 1, &g_sub_fr[k].fence, VK_TRUE, 2000000ull) != VK_SUCCESS) { vka_tex_drop(im); return; }
    if (g_sub_fr[k].held) { vka_tex_drop(g_sub_fr[k].held); g_sub_fr[k].held = NULL; }

    uint32_t idx = 0;
    VkResult r = vk.vkAcquireNextImageKHR(V.dev, g_sub_swap, 1000000ull, g_sub_fr[k].acq, VK_NULL_HANDLE, &idx);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { g_sub_recreate = 1; vka_tex_drop(im); return; }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) { vka_tex_drop(im); return; }
    if (r && r != VK_SUBOPTIMAL_KHR) { vka_tex_drop(im); return; }

    if (use_snap) pthread_mutex_lock(&g_sub_snap_mu);
    VkImage src_img = use_snap ? g_sub_snap.img[snap_slot] : im->img;
    VkImageLayout src_lay = use_snap ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
    int sw = use_snap ? (int)g_sub_snap.w : (int)im->w;
    int sh = use_snap ? (int)g_sub_snap.h : (int)im->h;
    if (!src_img || sw <= 0 || sh <= 0) {
        if (use_snap) pthread_mutex_unlock(&g_sub_snap_mu);
        vka_tex_drop(im);
        return;
    }

    vk.vkResetFences(V.dev, 1, &g_sub_fr[k].fence);
    VkCommandBuffer cb = g_sub_fr[k].cb;
    vk.vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vk.vkBeginCommandBuffer(cb, &bi);

    vka_img_barrier(cb, g_sub_simg[idx], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    int ew = (int)g_sub_ext.width, eh = (int)g_sub_ext.height;
    int fr[4]; vka_fit_rect(ew, eh, sw, sh, 0, 100, 5000, 5000, fr);
    int dx = fr[0], dy = fr[1], dw = fr[2], dh = fr[3];
    if (dw < ew || dh < eh) {
        VkClearColorValue black = {{0, 0, 0, 1}};
        VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vk.vkCmdClearColorImage(cb, g_sub_simg[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rg);
        vka_barrier(cb);
    }
    vka_barrier(cb);
    int y0 = 0, y1 = sh;
    if (vka_present_origin_ll()) { y0 = sh; y1 = 0; }
    VkImageBlit b = {
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, y0, 0}, {sw, y1, 1}},
        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{dx, dy, 0}, {dx + dw, dy + dh, 1}},
    };
    vk.vkCmdBlitImage(cb, src_img, src_lay, g_sub_simg[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
    vka_img_barrier(cb, g_sub_simg[idx], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    vk.vkEndCommandBuffer(cb);

    VkPipelineStageFlags wait_st = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo si = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &g_sub_fr[k].acq,
        .pWaitDstStageMask = &wait_st, .commandBufferCount = 1, .pCommandBuffers = &cb,
        .signalSemaphoreCount = 1, .pSignalSemaphores = &g_sub_sdone[idx],
    };
    pthread_mutex_lock(&V.qmu);
    r = vka_hung() ? VK_ERROR_DEVICE_LOST : vk.vkQueueSubmit(V.q, 1, &si, g_sub_fr[k].fence);
    VkResult pr = r;
    if (!r) {
        VkPresentInfoKHR pi = {
            VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &g_sub_sdone[idx],
            .swapchainCount = 1, .pSwapchains = &g_sub_swap, .pImageIndices = &idx,
        };
        pr = vk.vkQueuePresentKHR(V.q, &pi);
    }
    pthread_mutex_unlock(&V.qmu);
    if (use_snap) pthread_mutex_unlock(&g_sub_snap_mu);
    g_sub_fr[k].held = im;
    if (pr == VK_ERROR_OUT_OF_DATE_KHR) g_sub_recreate = 1;
}
