// Atividade do APK de diagnóstico. GPL-3.0
package io.github.dmc3hdrecomp.diag;

import android.content.Intent;
import org.libsdl.app.SDLActivity;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public class DiagActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "SDL3", "dxvk_dxgi", "dxvk_d3d11", "main" };
    }

    /** Chamado pelo código nativo (toque na tela): compartilha o conteúdo do relatório como texto. */
    public void shareReport(final String path) {
        runOnUiThread(() -> {
            try {
                String json = new String(Files.readAllBytes(new File(path).toPath()), StandardCharsets.UTF_8);
                Intent send = new Intent(Intent.ACTION_SEND);
                send.setType("text/plain");
                send.putExtra(Intent.EXTRA_SUBJECT, "relatorio.json - DMC3 Diagnóstico");
                send.putExtra(Intent.EXTRA_TEXT, json);
                startActivity(Intent.createChooser(send, getString(R.string.share_title)));
            } catch (Exception e) {
                android.util.Log.e("dmc3diag", "shareReport falhou", e);
            }
        });
    }
}
