package com.bobdoors.rendererhost;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.Bundle;
import android.view.Gravity;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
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
    private boolean bundleLoaded;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.rgb(13, 17, 24));
        root.setFitsSystemWindows(true);

        SurfaceView surface = new SurfaceView(this);
        surface.setBackgroundColor(Color.rgb(20, 27, 38));
        surface.getHolder().addCallback(this);
        root.addView(surface, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        LinearLayout overlay = new LinearLayout(this);
        overlay.setOrientation(LinearLayout.VERTICAL);
        overlay.setPadding(dp(18), dp(14), dp(18), dp(12));
        overlay.setGravity(Gravity.FILL);
        root.addView(overlay, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        TextView title = label("Native Renderer Host", 23, Color.WHITE);
        overlay.addView(title, matchWrap());

        TextView subtitle = label(
                "Experimental Android surface and native-library diagnostic",
                12, Color.rgb(170, 183, 201));
        overlay.addView(subtitle, matchWrap());

        View spacer = new View(this);
        overlay.addView(spacer, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout footer = new LinearLayout(this);
        footer.setOrientation(LinearLayout.VERTICAL);
        footer.setPadding(dp(10), dp(8), dp(10), dp(8));
        footer.setBackgroundColor(Color.rgb(13, 17, 24));
        overlay.addView(footer, matchWrap());

        surfaceStatus = label("Surface: waiting for creation", 13,
                Color.rgb(195, 207, 222));
        footer.addView(surfaceStatus, matchWrap());

        bundleStatus = label(buildBundleReport(), 13,
                Color.rgb(244, 190, 115));
        LinearLayout.LayoutParams reportParams = matchWrap();
        reportParams.topMargin = dp(5);
        footer.addView(bundleStatus, reportParams);

        Button loadButton = new Button(this);
        loadButton.setText("CHECK AND LOAD NATIVE LIBRARIES");
        loadButton.setOnClickListener(this::loadNativeBundle);
        LinearLayout.LayoutParams buttonParams = matchWrap();
        buttonParams.topMargin = dp(5);
        footer.addView(loadButton, buttonParams);

        TextView note = label(
                "Library loading does not start Roblox. Its original Java bootstrap "
                        + "and engine parameters are still required.",
                11, Color.rgb(150, 164, 183));
        LinearLayout.LayoutParams noteParams = matchWrap();
        noteParams.topMargin = dp(4);
        footer.addView(note, noteParams);

        setContentView(root);
    }

    private void loadNativeBundle(View ignored) {
        if (bundleLoaded) {
            bundleStatus.setText("All 8 native libraries are already loaded. "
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
            new AlertDialog.Builder(this)
                    .setTitle("Native bundle incomplete")
                    .setMessage("Missing " + missing.size() + " of "
                            + NATIVE_LIBRARIES.length + " libraries:\n\n"
                            + String.join("\n", missing)
                            + "\n\nThe public CI build excludes these proprietary "
                            + "files. A local build can package authorized files from "
                            + "app/src/main/jniLibs/arm64-v8a/.")
                    .setPositiveButton("OK", null)
                    .show();
            bundleStatus.setText("Native libraries: " + missing.size()
                    + " missing; " + (NATIVE_LIBRARIES.length - missing.size())
                    + " present.");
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
            bundleStatus.setText("All 8 native libraries loaded. "
                    + "Roblox app-bridge initialization is still pending.");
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

        if (present == NATIVE_LIBRARIES.length) {
            return "Native libraries: 8/8 packaged (ARM64).";
        }

        return "Native libraries: " + present + "/8 packaged. "
                + "Public builds omit proprietary binaries.";
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        surfaceStatus.setText("Surface: created");
        drawStatusFrame(holder);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (width > 0 && height > 0) {
            surfaceStatus.setText("Surface: " + width + " × " + height + " pixels");
            drawStatusFrame(holder);
        } else {
            surfaceStatus.setText("Surface: waiting for a non-zero size");
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        surfaceStatus.setText("Surface: destroyed");
    }

    private void drawStatusFrame(SurfaceHolder holder) {
        Canvas canvas = null;

        try {
            canvas = holder.lockCanvas();
            if (canvas == null || canvas.getWidth() <= 0 || canvas.getHeight() <= 0) {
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
