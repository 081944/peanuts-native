package dev.nxnative.android;

/** The pinned a7xx driver is the default on Snapdragon 8 Gen 2, including its QCS variant. */
final class BundledDriverPolicy {
    private BundledDriverPolicy() {}
    static boolean supported(String soc) {
        return "SM8550".equalsIgnoreCase(soc) || "QCS8550".equalsIgnoreCase(soc);
    }
}
