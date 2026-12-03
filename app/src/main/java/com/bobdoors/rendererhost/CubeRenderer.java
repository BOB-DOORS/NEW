package com.bobdoors.rendererhost;

import android.opengl.GLES20;
import android.opengl.GLSurfaceView;
import android.opengl.Matrix;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
import java.util.ArrayList;
import java.util.List;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

final class CubeRenderer implements GLSurfaceView.Renderer {
    private static final int STRIDE_BYTES = 7 * 4;
    private static final float[] VERTICES = buildVertices();

    private final Runnable readyCallback;
    private final float[] projection = new float[16];
    private final float[] view = new float[16];
    private final float[] model = new float[16];
    private final float[] viewProjection = new float[16];
    private final float[] mvp = new float[16];

    private FloatBuffer vertexBuffer;
    private int program;
    private int positionHandle;
    private int colorHandle;
    private int matrixHandle;
    private int width;
    private int height;
    private long previousFrameNanos;
    private float angle;

    CubeRenderer(Runnable readyCallback) {
        this.readyCallback = readyCallback;
        vertexBuffer = ByteBuffer.allocateDirect(VERTICES.length * 4)
                .order(ByteOrder.nativeOrder())
                .asFloatBuffer();
        vertexBuffer.put(VERTICES).position(0);
    }

    @Override
    public void onSurfaceCreated(GL10 unused, EGLConfig config) {
        GLES20.glClearColor(0.055f, 0.075f, 0.11f, 1f);
        GLES20.glEnable(GLES20.GL_DEPTH_TEST);
        GLES20.glDepthFunc(GLES20.GL_LEQUAL);
        GLES20.glDisable(GLES20.GL_CULL_FACE);

        String vertexShader =
                "uniform mat4 uMvpMatrix;\n" +
                "attribute vec3 aPosition;\n" +
                "attribute vec4 aColor;\n" +
                "varying vec4 vColor;\n" +
                "void main() {\n" +
                "  gl_Position = uMvpMatrix * vec4(aPosition, 1.0);\n" +
                "  vColor = aColor;\n" +
                "}\n";

        String fragmentShader =
                "precision mediump float;\n" +
                "varying vec4 vColor;\n" +
                "void main() { gl_FragColor = vColor; }\n";

        program = createProgram(vertexShader, fragmentShader);
        positionHandle = GLES20.glGetAttribLocation(program, "aPosition");
        colorHandle = GLES20.glGetAttribLocation(program, "aColor");
        matrixHandle = GLES20.glGetUniformLocation(program, "uMvpMatrix");

        Matrix.setLookAtM(view, 0,
                0f, 0f, 5f,
                0f, 0f, 0f,
                0f, 1f, 0f);
        previousFrameNanos = System.nanoTime();

        if (readyCallback != null) {
            readyCallback.run();
        }
    }

    @Override
    public void onSurfaceChanged(GL10 unused, int width, int height) {
        this.width = Math.max(1, width);
        this.height = Math.max(1, height);
        GLES20.glViewport(0, 0, this.width, this.height);

        float aspect = (float) this.width / (float) this.height;
        Matrix.perspectiveM(projection, 0, 45f, aspect, 0.1f, 100f);
    }

    @Override
    public void onDrawFrame(GL10 unused) {
        GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT | GLES20.GL_DEPTH_BUFFER_BIT);

        if (program == 0 || width == 0 || height == 0) {
            return;
        }

        long now = System.nanoTime();
        float deltaSeconds = Math.min((now - previousFrameNanos) / 1_000_000_000f, 0.05f);
        previousFrameNanos = now;
        angle = (angle + deltaSeconds * 42f) % 360f;

        Matrix.setIdentityM(model, 0);
        Matrix.rotateM(model, 0, angle, 0.65f, 1f, 0.25f);
        Matrix.multiplyMM(viewProjection, 0, projection, 0, view, 0);
        Matrix.multiplyMM(mvp, 0, viewProjection, 0, model, 0);

        GLES20.glUseProgram(program);
        GLES20.glUniformMatrix4fv(matrixHandle, 1, false, mvp, 0);

        vertexBuffer.position(0);
        GLES20.glEnableVertexAttribArray(positionHandle);
        GLES20.glVertexAttribPointer(
                positionHandle, 3, GLES20.GL_FLOAT, false,
                STRIDE_BYTES, vertexBuffer);

        vertexBuffer.position(3);
        GLES20.glEnableVertexAttribArray(colorHandle);
        GLES20.glVertexAttribPointer(
                colorHandle, 4, GLES20.GL_FLOAT, false,
                STRIDE_BYTES, vertexBuffer);

        GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, VERTICES.length / 7);

        GLES20.glDisableVertexAttribArray(positionHandle);
        GLES20.glDisableVertexAttribArray(colorHandle);
    }

    private static int createProgram(String vertexSource, String fragmentSource) {
        int vertex = compileShader(GLES20.GL_VERTEX_SHADER, vertexSource);
        int fragment = compileShader(GLES20.GL_FRAGMENT_SHADER, fragmentSource);

        int result = GLES20.glCreateProgram();
        GLES20.glAttachShader(result, vertex);
        GLES20.glAttachShader(result, fragment);
        GLES20.glLinkProgram(result);

        int[] status = new int[1];
        GLES20.glGetProgramiv(result, GLES20.GL_LINK_STATUS, status, 0);
        String log = GLES20.glGetProgramInfoLog(result);

        GLES20.glDeleteShader(vertex);
        GLES20.glDeleteShader(fragment);

        if (status[0] == 0) {
            GLES20.glDeleteProgram(result);
            throw new IllegalStateException("OpenGL program link failed: " + log);
        }

        return result;
    }

    private static int compileShader(int type, String source) {
        int shader = GLES20.glCreateShader(type);
        GLES20.glShaderSource(shader, source);
        GLES20.glCompileShader(shader);

        int[] status = new int[1];
        GLES20.glGetShaderiv(shader, GLES20.GL_COMPILE_STATUS, status, 0);
        String log = GLES20.glGetShaderInfoLog(shader);

        if (status[0] == 0) {
            GLES20.glDeleteShader(shader);
            throw new IllegalStateException("OpenGL shader compile failed: " + log);
        }

        return shader;
    }

    private static float[] buildVertices() {
        List<Float> data = new ArrayList<>();

        float[] red = {0.95f, 0.22f, 0.20f, 1f};
        float[] green = {0.20f, 0.82f, 0.36f, 1f};
        float[] blue = {0.20f, 0.48f, 0.98f, 1f};
        float[] yellow = {0.98f, 0.78f, 0.18f, 1f};
        float[] purple = {0.68f, 0.34f, 0.95f, 1f};
        float[] cyan = {0.15f, 0.82f, 0.88f, 1f};

        addFace(data,
                new float[]{-1f, -1f, 1f}, new float[]{1f, -1f, 1f},
                new float[]{1f, 1f, 1f}, new float[]{-1f, 1f, 1f}, red);
        addFace(data,
                new float[]{1f, -1f, -1f}, new float[]{-1f, -1f, -1f},
                new float[]{-1f, 1f, -1f}, new float[]{1f, 1f, -1f}, green);
        addFace(data,
                new float[]{1f, -1f, 1f}, new float[]{1f, -1f, -1f},
                new float[]{1f, 1f, -1f}, new float[]{1f, 1f, 1f}, blue);
        addFace(data,
                new float[]{-1f, -1f, -1f}, new float[]{-1f, -1f, 1f},
                new float[]{-1f, 1f, 1f}, new float[]{-1f, 1f, -1f}, yellow);
        addFace(data,
                new float[]{-1f, 1f, 1f}, new float[]{1f, 1f, 1f},
                new float[]{1f, 1f, -1f}, new float[]{-1f, 1f, -1f}, purple);
        addFace(data,
                new float[]{-1f, -1f, -1f}, new float[]{1f, -1f, -1f},
                new float[]{1f, -1f, 1f}, new float[]{-1f, -1f, 1f}, cyan);

        float[] result = new float[data.size()];
        for (int i = 0; i < data.size(); i++) {
            result[i] = data.get(i);
        }
        return result;
    }

    private static void addFace(List<Float> data,
                                float[] a, float[] b, float[] c, float[] d,
                                float[] color) {
        addVertex(data, a, color);
        addVertex(data, b, color);
        addVertex(data, c, color);
        addVertex(data, a, color);
        addVertex(data, c, color);
        addVertex(data, d, color);
    }

    private static void addVertex(List<Float> data, float[] position, float[] color) {
        for (float value : position) {
            data.add(value);
        }
        for (float value : color) {
            data.add(value);
        }
    }
}
