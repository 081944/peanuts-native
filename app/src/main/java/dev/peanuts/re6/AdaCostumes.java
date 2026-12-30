package dev.peanuts.re6;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import dev.peanuts.NativeCompanion;

/** Experimental Ada model requests; the native unit update owns every guest call. */
public final class AdaCostumes extends NativeCompanion {
    public AdaCostumes(Activity activity) { }
    private static native int backendState();
    private static native int costumeStatus();
    private static native boolean requestCostume(int costume);

    @Override public int state() {
        try { return backendState(); }
        catch (UnsatisfiedLinkError error) { return 2; }
    }
    @Override public View createView(Context context) { return new CostumeView(context); }

    private static final class CostumeView extends LinearLayout implements NativeCompanion.Lifecycle {
        private final Handler handler = new Handler(Looper.getMainLooper());
        private final TextView status;
        private final Button original, replacement, whiteDress;
        private boolean running;
        private final Runnable refresh = new Runnable() {
            @Override public void run() {
                if (!running) return;
                int current;
                try { current = costumeStatus(); }
                catch (UnsatisfiedLinkError error) { current = -1; }
                String text;
                switch (current) {
                    case 0: text = "Enter an Ada campaign stage"; break;
                    case 1: text = "Original costume selected"; break;
                    case 2: text = "Ada replacement selected"; break;
                    case 3: text = "White dress (Qipao) selected"; break;
                    case 11: case 12: case 13: text = "Loading costume resources..."; break;
                    case -2: text = "Model compatibility check refused the change"; break;
                    case -3: text = "Model verification failed; restart the game"; break;
                    case -4: text = "Waiting for Ada's original materials..."; break;
                    default: text = "Costume resource request failed";
                }
                status.setText(text);
                boolean ready = current == 1 || current == 2 || current == 3 || current == -1 || current == -2;
                original.setEnabled(ready);
                replacement.setEnabled(ready);
                whiteDress.setEnabled(ready);
                handler.postDelayed(this, 250);
            }
        };

        CostumeView(Context context) {
            super(context);
            setOrientation(VERTICAL);
            int pad = (int)(24 * getResources().getDisplayMetrics().density);
            setPadding(pad, pad, pad, pad);
            setBackgroundColor(Color.rgb(20, 23, 28));
            TextView title = new TextView(context);
            title.setText("Ada Costumes");
            title.setTextSize(24);
            title.setTextColor(Color.WHITE);
            addView(title);
            status = new TextView(context);
            status.setTextSize(18);
            status.setTextColor(Color.LTGRAY);
            status.setPadding(0, pad / 2, 0, pad / 2);
            addView(status);
            original = button(context, "Original", 1);
            replacement = button(context, "Ada replacement", 2);
            whiteDress = button(context, "White dress (Qipao)", 3);
        }

        private Button button(Context context, String label, int costume) {
            Button button = new Button(context);
            button.setText(label);
            button.setEnabled(false);
            button.setOnClickListener(view -> {
                if (!requestCostume(costume))
                    Toast.makeText(context, "No active Ada or another request is pending", Toast.LENGTH_SHORT).show();
            });
            addView(button, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
            return button;
        }

        @Override public void start() {
            if (running) return;
            running = true;
            handler.post(refresh);
        }
        @Override public void stop() {
            running = false;
            handler.removeCallbacks(refresh);
        }
    }
}
