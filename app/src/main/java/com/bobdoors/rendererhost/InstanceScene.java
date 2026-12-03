package com.bobdoors.rendererhost;

import android.content.Context;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

final class InstanceScene {
    static final int FLOATS_PER_INSTANCE = 15;
    private static final int MAX_INSTANCES = 512;

    private InstanceScene() {}

    static float[] load(Context context) throws IOException, JSONException {
        byte[] bytes;
        try (InputStream input = context.getAssets().open("scene/instances.json");
             ByteArrayOutputStream output = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[4096];
            int read;
            while ((read = input.read(buffer)) != -1) output.write(buffer, 0, read);
            bytes = output.toByteArray();
        }

        JSONObject root = new JSONObject(new String(bytes, StandardCharsets.UTF_8));
        if (!"instance-scene".equals(root.optString("format")) || root.optInt("version") != 1)
            throw new JSONException("Expected instance-scene version 1");

        JSONArray instances = root.getJSONArray("instances");
        if (instances.length() == 0 || instances.length() > MAX_INSTANCES)
            throw new JSONException("Scene must contain 1–512 instances");

        float[] packed = new float[instances.length() * FLOATS_PER_INSTANCE];
        int offset = 0;
        for (int index = 0; index < instances.length(); index++) {
            JSONObject item = instances.getJSONObject(index);
            String shapeName = item.optString("shape", "Block").toLowerCase(Locale.ROOT);
            float shape;
            switch (shapeName) {
                case "block": shape = 0.0f; break;
                case "sphere": shape = 1.0f; break;
                case "cylinder": shape = 2.0f; break;
                default: throw new JSONException("Unsupported shape at instance " + index + ": " + shapeName);
            }

            float[] position = vector(item, "position", new float[]{0.0f, 0.0f, 0.0f});
            float[] size = vector(item, "size", new float[]{1.0f, 1.0f, 1.0f});
            float[] rotation = vector(item, "rotation", new float[]{0.0f, 0.0f, 0.0f});
            float[] color = vector(item, "color", new float[]{0.56f, 0.56f, 0.57f});
            float roughness = (float) item.optDouble("roughness", 0.55);
            float metallic = (float) item.optDouble("metallic", 0.0);

            packed[offset++] = shape;
            for (float value : position) packed[offset++] = value;
            for (float value : size) packed[offset++] = value;
            for (float value : rotation) packed[offset++] = value;
            for (float value : color) packed[offset++] = value;
            packed[offset++] = roughness;
            packed[offset++] = metallic;
        }
        return packed;
    }

    private static float[] vector(JSONObject object, String key, float[] fallback) throws JSONException {
        JSONArray array = object.optJSONArray(key);
        if (array == null) return fallback;
        if (array.length() != 3) throw new JSONException(key + " must contain exactly 3 numbers");
        float[] result = new float[3];
        for (int i = 0; i < 3; i++) {
            double value = array.getDouble(i);
            if (Double.isNaN(value) || Double.isInfinite(value)
                    || value > Float.MAX_VALUE || value < -Float.MAX_VALUE)
                throw new JSONException(key + " contains an invalid number");
            result[i] = (float) value;
        }
        return result;
    }
}
