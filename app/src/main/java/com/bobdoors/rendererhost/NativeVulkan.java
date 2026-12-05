package com.bobdoors.rendererhost;

import android.content.res.AssetManager;
import android.view.Surface;

final class NativeVulkan {
    static {
        System.loadLibrary("vulkanrenderer");
    }

    private NativeVulkan() {}

    static native String start(Surface surface, AssetManager assets, float[] instances);
    static native String runLuauSmokeTest();
    static native void orbit(float yawDelta, float pitchDelta, float zoomDelta);
    static native void resize();
    static native void stop();
    static native int getFps();
    static native int getMsaaSamples();
}
