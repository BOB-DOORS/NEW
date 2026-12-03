package com.bobdoors.rendererhost;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.view.Gravity;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

public final class MainActivity extends Activity implements SurfaceHolder.Callback {
    private static final int REQUEST_NATIVE_FOLDER = 4101;
    private static final String PREFS = "native_renderer_host";
    private static final String PREF_FOLDER_URI = "native_folder_uri";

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
    private Uri nativeFolderUri;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        String savedUri = getPreferences(MODE_PRIVATE)
                .getString(PREF_FOLDER_URI, null);
        if (savedUri != null) {
            nativeFolderUri = Uri.parse(savedUri);
        }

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
                "Android surface and ARM64 native-library checker",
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

        bundleStatus = label(buildFolderReport(), 13,
                Color.rgb(244, 190, 115));
        LinearLayout.LayoutParams reportParams = matchWrap();
        reportParams.topMargin = dp(5);
        footer.addView(bundleStatus, reportParams);

        Button selectButton = new Button(this);
        selectButton.setText("SELECT DOWNLOADS/NATIVE-RENDERER FOLDER");
        selectButton.setOnClickListener(view -> selectNativeFolder());
        LinearLayout.LayoutParams buttonParams = matchWrap();
        buttonParams.topMargin = dp(5);
        footer.addView(selectButton, buttonParams);

        Button checkButton = new Button(this);
        checkButton.setText("CHECK SELECTED LIBRARIES");
        checkButton.setOnClickListener(view -> checkSelectedFolder());
        footer.addView(checkButton, matchWrap());

        TextView note = label(
                "Checks filenames and ARM64 ELF headers only. Files in Downloads "
                        + "are not loaded or used to start the Roblox engine.",
                11, Color.rgb(150, 164, 183));
        LinearLayout.LayoutParams noteParams = matchWrap();
        noteParams.topMargin = dp(4);
        footer.addView(note, noteParams);

        setContentView(root);

        if (nativeFolderUri != null) {
            checkSelectedFolder();
        }
    }

    private void selectNativeFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        startActivityForResult(intent, REQUEST_NATIVE_FOLDER);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);

        if (requestCode != REQUEST_NATIVE_FOLDER || resultCode != RESULT_OK
                || data == null || data.getData() == null) {
            return;
        }

        Uri selectedUri = data.getData();
        int takeFlags = data.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION;

        try {
            getContentResolver().takePersistableUriPermission(selectedUri, takeFlags);
        } catch (SecurityException error) {
            showMessage("Folder permission unavailable",
                    "Android did not grant persistent read access. Please select "
                            + "the folder again and allow access.");
            return;
        }

        nativeFolderUri = selectedUri;
        getPreferences(MODE_PRIVATE).edit()
                .putString(PREF_FOLDER_URI, selectedUri.toString())
                .apply();

        checkSelectedFolder();
    }

    private void checkSelectedFolder() {
        if (nativeFolderUri == null) {
            bundleStatus.setText("No folder selected. Choose Downloads/native-renderer.");
            bundleStatus.setTextColor(Color.rgb(244, 190, 115));
            return;
        }

        Map<String, Uri> found = new HashMap<>();
        List<String> unreadable = new ArrayList<>();
        String folderName = nativeFolderUri.getLastPathSegment();

        try {
            String treeDocumentId =
                    DocumentsContract.getTreeDocumentId(nativeFolderUri);
            Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(
                    nativeFolderUri, treeDocumentId);

            String[] projection = {
                    DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME
            };

            try (Cursor cursor = getContentResolver().query(
                    childrenUri, projection, null, null, null)) {
                if (cursor == null) {
                    throw new IOException("Android returned no folder listing.");
                }

                int idColumn = cursor.getColumnIndexOrThrow(
                        DocumentsContract.Document.COLUMN_DOCUMENT_ID);
                int nameColumn = cursor.getColumnIndexOrThrow(
                        DocumentsContract.Document.COLUMN_DISPLAY_NAME);

                while (cursor.moveToNext()) {
                    String name = cursor.getString(nameColumn);
                    String documentId = cursor.getString(idColumn);

                    for (String expected : NATIVE_LIBRARIES) {
                        if (expected.equals(name)) {
                            found.put(name,
                                    DocumentsContract.buildDocumentUriUsingTree(
                                            nativeFolderUri, documentId));
                        }
                    }
                }
            }

            List<String> valid = new ArrayList<>();
            List<String> missing = new ArrayList<>();

            for (String expected : NATIVE_LIBRARIES) {
                Uri fileUri = found.get(expected);

                if (fileUri == null) {
                    missing.add(expected);
                } else if (isArm64Elf(fileUri)) {
                    valid.add(expected);
                } else {
                    unreadable.add(expected);
                }
            }

            StringBuilder report = new StringBuilder();
            report.append("Folder: ").append(folderName == null
                    ? "selected folder" : folderName).append("\n");
            report.append("Valid ARM64 libraries: ").append(valid.size())
                    .append("/").append(NATIVE_LIBRARIES.length);

            if (!missing.isEmpty()) {
                report.append("\nMissing: ").append(String.join(", ", missing));
            }
            if (!unreadable.isEmpty()) {
                report.append("\nWrong format or unreadable: ")
                        .append(String.join(", ", unreadable));
            }

            bundleStatus.setText(report.toString());
            bundleStatus.setTextColor(
                    valid.size() == NATIVE_LIBRARIES.length
                            ? Color.rgb(130, 220, 164)
                            : Color.rgb(244, 190, 115));

            if (valid.size() == NATIVE_LIBRARIES.length) {
                showMessage("All 8 libraries verified",
                        "All expected files were found in the selected folder "
                                + "and have 64-bit little-endian ARM64 ELF headers. "
                                + "This does not test whether Android can load them "
                                + "or whether the Roblox engine can initialize.");
            }
        } catch (Exception error) {
            bundleStatus.setText("Could not scan selected folder: "
                    + error.getClass().getSimpleName() + ": "
                    + String.valueOf(error.getMessage()));
            bundleStatus.setTextColor(Color.rgb(255, 145, 145));
        }
    }

    private boolean isArm64Elf(Uri uri) {
        byte[] header = new byte[20];

        try (InputStream input = getContentResolver().openInputStream(uri)) {
            if (input == null) {
                return false;
            }

            int offset = 0;
            while (offset < header.length) {
                int read = input.read(header, offset, header.length - offset);
                if (read < 0) {
                    return false;
                }
                offset += read;
            }

            return (header[0] & 255) == 0x7f
                    && header[1] == 'E'
                    && header[2] == 'L'
                    && header[3] == 'F'
                    && (header[4] & 255) == 2
                    && (header[5] & 255) == 1
                    && (header[18] & 255) == 183
                    && (header[19] & 255) == 0;
        } catch (IOException | SecurityException error) {
            return false;
        }
    }

    private String buildFolderReport() {
        return nativeFolderUri == null
                ? "No library folder selected. Select Downloads/native-renderer."
                : "Saved library folder found. Tap CHECK SELECTED LIBRARIES.";
    }

    private void showMessage(String title, String message) {
        new AlertDialog.Builder(this)
                .setTitle(title)
                .setMessage(message)
                .setPositiveButton("OK", null)
                .show();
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
