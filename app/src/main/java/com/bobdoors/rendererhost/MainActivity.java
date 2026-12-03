package com.bobdoors.rendererhost;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.Bundle;
import android.view.Gravity;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

public final class MainActivity extends Activity implements SurfaceHolder.Callback {
    private static final String[] NATIVE_LIBRARIES = {
            "libbacktrace-native.so",
            "libdatastore_shared_counter.so",
            "libimage_processing_util_jni.so",
            "librenderscript-toolkit.so",
            "libsurface_util_jni.so",
            "libtrampoline.so",
            "libzstd-jni-1.5.7-6.so",
            "libroblox.so"
    };

    private TextView bundleStatus;
    private TextView surfaceStatus;
    private SurfaceView surfaceView;
    private boolean surfaceReady;
    private boolean bundleLoaded;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(18), dp(16), dp(18), dp(16));
        root.setBackgroundColor(Color.rgb(13, 17, 24));
        root.setFitsSystemWindows(true);

        TextView title = label("Native Renderer Host", 24, Color.WHITE);
        root.addView(title, matchWrap());

        TextView subtitle = label(
                "Experimental Android surface and native-library diagnostic",
                13, Color.rgb(170, 183, 201));
        root.addView(subtitle, matchWrap());

        surfaceView = new SurfaceView(this);
        surfaceView.setBackgroundColor(Color.rgb(20, 27, 38));
        surfaceView.getHolder().addCallback(this);
        LinearLayout.LayoutParams surfaceParams =
                new LinearLayout.LayoutParams(
                        LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f);
        surfaceParams.topMargin = dp(14);
        surfaceParams.bottomMargin = dp(14);
        root.addView(surfaceView, surfaceParams);

        surfaceStatus = label("Surface: waiting for creation", 14,
                Color.rgb(195, 207, 222));
        root.addView(surfaceStatus, matchWrap());

        bundleStatus = label(buildBundleReport(), 13,
                Color.rgb(244, 190, 115));
        LinearLayout.LayoutParams reportParams = matchWrap();
        reportParams.topMargin = dp(8);
        root.addView(bundleStatus, reportParams);

        Button loadButton = new Button(this);
        loadButton.setText("Check and load native libraries");
        loadButton.setOnClickListener(this::loadNativeBundle);
        LinearLayout.LayoutParams buttonParams = matchWrap();
        buttonParams.topMargin = dp(10);
        root.addView(loadButton, buttonParams);

        TextView note = label(
                "This build does not start Roblox or initialize its renderer. "
                        + "The original Android bootstrap also requires its Java-side "
                        + "settings, callbacks, parameter objects and app lifecycle.",
                12, Color.rgb(150, 164, 183));
        LinearLayout.LayoutParams noteParams = matchWrap();
        noteParams.topMargin = dp(8);
        root.addView(note, noteParams);

        setContentView(root);
    }

    private void loadNativeBundle(View ignored) {
        if (bundleLoaded) {
            bundleStatus.setText("Native library bundle is already loaded. "
                    + "Renderer initialization has not been attempted.");
            return;
        }

        File nativeDir = new File(getApplicationInfo().nativeLibraryDir);
        List<String> missing = new ArrayList<>();

        for (String library : NATIVE_LIBRARIES) {
            if (!new File(nativeDir, library).isFile()) {
                missing.add(library);
            }
        }

        if (!missing.isEmpty()) {
            bundleStatus.setText("Native bundle incomplete. Missing "
                    + missing.size() + " of " + NATIVE_LIBRARIES.length
                    + " libraries in the installed APK:\n"
                    + String.join("\n", missing));
            return;
        }

        try {
            System.loadLibrary("backtrace-native");
            System.loadLibrary("datastore_shared_counter");
            System.loadLibrary("image_processing_util_jni");
            System.loadLibrary("renderscript-toolkit");
            System.loadLibrary("surface_util_jni");
            System.loadLibrary("trampoline");
            System.loadLibrary("zstd-jni-1.5.7-6");
            System.loadLibrary("roblox");

            bundleLoaded = true;
            bundleStatus.setText("All 8 native libraries loaded successfully. "
                    + "This confirms library loading only; the Roblox app bridge "
                    + "and renderer are not initialized.");
            bundleStatus.setTextColor(Color.rgb(130, 220, 164));
        } catch (LinkageError | SecurityException error) {
            bundleStatus.setText("Native load failed: "
                    + error.getClass().getSimpleName() + ": "
                    + String.valueOf(error.getMessage()));
            bundleStatus.setTextColor(Color.rgb(255, 145, 145));
        }
    }

    private String buildBundleReport() {
        File nativeDir = new File(getApplicationInfo().nativeLibraryDir);
        int present = 0;

        for (String library : NATIVE_LIBRARIES) {
            if (new File(nativeDir, library).isFile()) {
                present++;
            }
        }

        return "Native bundle: " + present + "/" + NATIVE_LIBRARIES.length
                + " libraries packaged. The public CI build intentionally "
                + "omits proprietary Roblox binaries.";
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        surfaceReady = true;
        surfaceStatus.setText("Surface: created and available");
        drawStatusFrame(holder);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        surfaceReady = true;
        surfaceStatus.setText("Surface: " + width + " × " + height + " pixels");
        drawStatusFrame(holder);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        surfaceReady = false;
        surfaceStatus.setText("Surface: destroyed");
    }

    private void drawStatusFrame(SurfaceHolder holder) {
        Canvas canvas = null;

        try {
            canvas = holder.lockCanvas();
            if (canvas == null) {
                return;
            }

            canvas.drawColor(Color.rgb(20, 27, 38));

            Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            paint.setColor(Color.rgb(210, 220, 235));
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setTextSize(dp(18));
            canvas.drawText("Android Surface Ready",
                    canvas.getWidth() / 2f, canvas.getHeight() / 2f, paint);

            paint.setColor(Color.rgb(145, 160, 180));
            paint.setTextSize(dp(12));
            canvas.drawText("Renderer is not initialized",
                    canvas.getWidth() / 2f,
                    canvas.getHeight() / 2f + dp(25), paint);
        } finally {
            if (canvas != null) {
                holder.unlockCanvasAndPost(canvas);
            }
        }
    }

    private TextView label(String value, int sizeSp, int color) {
        TextView text = new TextView(this);
        text.setText(value);
        text.setTextSize(sizeSp);
        text.setTextColor(color);
        text.setGravity(Gravity.START);
        return text;
    }

    private LinearLayout.LayoutParams matchWrap() {
        return new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }
}
