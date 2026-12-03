package com.bobdoors.rendererhost;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.Display;
import android.view.WindowManager;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.MotionEvent;
import android.widget.FrameLayout;
import android.widget.TextView;

public final class MainActivity extends Activity implements SurfaceHolder.Callback {
    private TextView status;
    private TextView fpsOverlay;
    private final Handler fpsHandler = new Handler(Looper.getMainLooper());
    private final Runnable fpsUpdate = new Runnable() {
        @Override public void run() {
            if (surfaceReady && fpsOverlay != null) {
                updatePreferredRefreshRate();
                fpsOverlay.setText("FPS: " + NativeVulkan.getFps() + "  ·  " + NativeVulkan.getMsaaSamples() + "× MSAA  ·  " + Math.round(activeRefreshRate) + "Hz");
                fpsHandler.postDelayed(this, 500);
            }
        }
    };
    private SurfaceHolder currentHolder;
    private boolean surfaceReady;
    private float activeRefreshRate = 60f;
    private float lastTouchX, lastTouchY, lastPinchDistance;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.rgb(10, 13, 20));

        SurfaceView surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));
        surfaceView.setKeepScreenOn(true);
        surfaceView.setOnTouchListener((view, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    lastTouchX = event.getX();
                    lastTouchY = event.getY();
                    lastPinchDistance = 0f;
                    return true;
                case MotionEvent.ACTION_POINTER_DOWN:
                    if (event.getPointerCount() >= 2) {
                        lastPinchDistance = pointerDistance(event);
                    }
                    return true;
                case MotionEvent.ACTION_MOVE:
                    if (event.getPointerCount() >= 2) {
                        float distance = pointerDistance(event);
                        if (lastPinchDistance > 0f && distance > 0f) {
                            float zoomDelta = (float) Math.log(distance / lastPinchDistance);
                            NativeVulkan.orbit(0f, 0f, zoomDelta);
                        }
                        lastPinchDistance = distance;
                    } else {
                        float x = event.getX();
                        float y = event.getY();
                        float dx = x - lastTouchX;
                        float dy = y - lastTouchY;
                        NativeVulkan.orbit(dx * 0.006f, -dy * 0.006f, 0f);
                        lastTouchX = x;
                        lastTouchY = y;
                    }
                    return true;
                case MotionEvent.ACTION_POINTER_UP:
                    int lifted = event.getActionIndex();
                    int remaining = lifted == 0 ? 1 : 0;
                    lastTouchX = event.getX(remaining);
                    lastTouchY = event.getY(remaining);
                    lastPinchDistance = 0f;
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    lastPinchDistance = 0f;
                    return true;
                default:
                    return true;
            }
        });

        status = new TextView(this);
        status.setText("Vulkan-only renderer · InstanceScene JSON\nWaiting for Android surface…");
        status.setTextColor(Color.WHITE);
        status.setTextSize(13);
        status.setGravity(Gravity.START);
        status.setPadding(dp(12), dp(9), dp(12), dp(9));
        status.setBackgroundColor(0x990A0D14);
        FrameLayout.LayoutParams statusParams = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START);
        statusParams.setMargins(dp(10), dp(10), dp(10), dp(10));
        root.addView(status, statusParams);

        fpsOverlay = new TextView(this);
        fpsOverlay.setText("FPS: --  ·  Vulkan");
        fpsOverlay.setTextColor(Color.WHITE);
        fpsOverlay.setTextSize(13);
        fpsOverlay.setPadding(dp(12), dp(9), dp(12), dp(9));
        fpsOverlay.setBackgroundColor(0x990A0D14);
        FrameLayout.LayoutParams fpsParams = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.END);
        fpsParams.setMargins(dp(10), dp(10), dp(10), dp(10));
        root.addView(fpsOverlay, fpsParams);

        TextView gestureHint = new TextView(this);
        gestureHint.setText("DRAG TO ORBIT  ·  PINCH TO ZOOM");
        gestureHint.setTextColor(Color.WHITE);
        gestureHint.setTextSize(12);
        gestureHint.setPadding(dp(14), dp(9), dp(14), dp(9));
        gestureHint.setBackgroundColor(0x990A0D14);
        FrameLayout.LayoutParams hintParams = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        hintParams.setMargins(dp(10), dp(10), dp(10), dp(22));
        root.addView(gestureHint, hintParams);
        setContentView(root);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        currentHolder = holder;
        surfaceReady = true;
        startRenderer();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (surfaceReady) NativeVulkan.resize();
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        surfaceReady = false;
        currentHolder = null;
        fpsHandler.removeCallbacks(fpsUpdate);
        NativeVulkan.stop();
        status.setText("Vulkan renderer stopped");
    }

    @Override
    protected void onPause() {
        fpsHandler.removeCallbacks(fpsUpdate);
        NativeVulkan.stop();
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (surfaceReady && currentHolder != null
                && currentHolder.getSurface() != null
                && currentHolder.getSurface().isValid()) {
            startRenderer();
        }
    }

    @Override
    protected void onDestroy() {
        fpsHandler.removeCallbacks(fpsUpdate);
        NativeVulkan.stop();
        super.onDestroy();
    }

    private void startRenderer() {
        if (currentHolder == null) return;
        updatePreferredRefreshRate();
        Surface surface = currentHolder.getSurface();
        if (surface == null || !surface.isValid()) return;
        try {
            float[] instances = InstanceScene.load(this);
            String rendererStatus = NativeVulkan.start(surface, getAssets(), instances);
            status.setText(rendererStatus + "\nInstances: " + (instances.length / InstanceScene.FLOATS_PER_INSTANCE)
                    + " · VSync refresh: " + Math.round(activeRefreshRate) + "Hz");
        } catch (Exception e) {
            status.setText("Instance scene load failed\n" + e.getMessage());
            return;
        }
        fpsHandler.removeCallbacks(fpsUpdate);
        fpsHandler.post(fpsUpdate);
    }


    private void updatePreferredRefreshRate() {
        Display display = getWindowManager().getDefaultDisplay();
        if (display == null) return;
        float hz = display.getRefreshRate();
        if (hz < 30f) return;
        activeRefreshRate = hz;
        WindowManager.LayoutParams params = getWindow().getAttributes();
        if (Math.abs(params.preferredRefreshRate - hz) > 0.5f) {
            params.preferredRefreshRate = hz;
            getWindow().setAttributes(params);
        }
        if (Build.VERSION.SDK_INT >= 30 && currentHolder != null) {
            Surface surface = currentHolder.getSurface();
            if (surface != null && surface.isValid()) {
                surface.setFrameRate(hz, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
            }
        }
    }

    private float pointerDistance(MotionEvent event) {
        float dx = event.getX(0) - event.getX(1);
        float dy = event.getY(0) - event.getY(1);
        return (float) Math.sqrt(dx * dx + dy * dy);
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }
}
