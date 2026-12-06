package com.s4ep1.nx;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

// Importa el .zip con default.xex y data.cpk de la copia del usuario.
// Solo copia esos dos archivos (por nombre base), así que no hay escape de rutas en el zip.
public class MainActivity extends Activity {
    private static final int REQ_PICK_ZIP = 1;
    private static final String XEX_SHA256 =
            "0a2525018d23e908cdcefd779e350d49f632f5773baf248108435cc8dac00a7b";

    private TextView status;
    private Button pick;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setPadding(48, 48, 48, 48);

        status = new TextView(this);
        status.setGravity(Gravity.CENTER);
        root.addView(status);

        pick = new Button(this);
        pick.setText("Elegir .zip del juego");
        pick.setOnClickListener(v -> pickZip());
        root.addView(pick);
        setContentView(root);

        if (gameInstalled()) {
            startGame();
        } else {
            status.setText("Elige el .zip con default.xex y data.cpk de tu copia del juego.");
        }
    }

    private File gameRoot() {
        return new File(getFilesDir(), "game_root");
    }

    private boolean gameInstalled() {
        File root = gameRoot();
        return new File(root, "default.xex").isFile() && new File(root, "data.cpk").isFile();
    }

    private void pickZip() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, REQ_PICK_ZIP);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_ZIP || resultCode != RESULT_OK
                || data == null || data.getData() == null) {
            return;
        }
        Uri uri = data.getData();
        pick.setEnabled(false);
        status.setText("Importando el juego... no cierres la app.");
        new Thread(() -> installFromZip(uri)).start();
    }

    private void installFromZip(Uri uri) {
        File tmp = new File(getFilesDir(), "game_root.tmp");
        try {
            deleteRecursive(tmp);
            if (!tmp.mkdirs()) throw new Exception("No se pudo crear la carpeta temporal");

            boolean hasXex = false, hasCpk = false;
            try (InputStream in = getContentResolver().openInputStream(uri);
                 ZipInputStream zin = new ZipInputStream(new BufferedInputStream(in))) {
                ZipEntry e;
                while ((e = zin.getNextEntry()) != null) {
                    if (e.isDirectory()) continue;
                    String name = new File(e.getName()).getName();
                    if (!name.equals("default.xex") && !name.equals("data.cpk")) continue;
                    try (OutputStream os = new FileOutputStream(new File(tmp, name))) {
                        byte[] buf = new byte[1 << 20];
                        int n;
                        while ((n = zin.read(buf)) > 0) os.write(buf, 0, n);
                    }
                    if (name.equals("default.xex")) hasXex = true;
                    else hasCpk = true;
                }
            }
            if (!hasXex || !hasCpk) throw new Exception("El .zip no trae default.xex y data.cpk");

            String sha = sha256(new File(tmp, "default.xex"));
            if (!XEX_SHA256.equals(sha)) {
                throw new Exception("default.xex no coincide con la copia esperada");
            }

            deleteRecursive(gameRoot());
            if (!tmp.renameTo(gameRoot())) throw new Exception("No se pudo instalar el juego");

            runOnUiThread(this::startGame);
        } catch (Exception ex) {
            deleteRecursive(tmp);
            runOnUiThread(() -> {
                pick.setEnabled(true);
                status.setText("Error: " + ex.getMessage() + "\nElige otro .zip.");
            });
        }
    }

    private void startGame() {
        startActivity(new Intent(this, GameActivity.class));
        finish();
    }

    private static String sha256(File f) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        try (InputStream in = new java.io.FileInputStream(f)) {
            byte[] buf = new byte[1 << 20];
            int n;
            while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
        }
        StringBuilder sb = new StringBuilder();
        for (byte b : md.digest()) sb.append(String.format("%02x", b));
        return sb.toString();
    }

    private static void deleteRecursive(File f) {
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) for (File k : kids) deleteRecursive(k);
        }
        f.delete();
    }
}
