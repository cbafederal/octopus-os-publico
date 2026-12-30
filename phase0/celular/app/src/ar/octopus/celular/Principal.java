package ar.octopus.celular;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.speech.RecognizerIntent;
import android.util.Base64;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;
import android.webkit.ValueCallback;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.Charset;
import java.security.KeyStore;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/**
 * OCTOPUS CELULAR. Una pantalla web guardada en la app y este puente chico con Android.
 *  - La página NO tiene internet: solo se sirven los archivos de la app. El único que sale a la red es pedir(), y solo a Groq.
 *  - La clave se guarda cifrada con el almacén de claves de Android; la página nunca la vuelve a ver.
 *  - Los programas que crea la IA corren en un marco aislado. Android muestra el puente también en los marcos, así que cada llamada
 *    exige una contraseña al azar que solo conoce la pantalla de OCTOPUS.
 */
public class Principal extends Activity {
    static final String CASA = "https://octopus.celular/";
    static final Charset U = Charset.forName("UTF-8");
    static final int DICTAR = 7;
    private WebView web;
    private String pase;
    private final ExecutorService hilos = Executors.newFixedThreadPool(2);
    private final ExecutorService hiloBajar = Executors.newSingleThreadExecutor(), hiloPensar = Executors.newSingleThreadExecutor();   // el cerebro piensa de a una cosa
    private Cerebro cerebro;
    private List<Cerebro.Modelo> modelos;
    private volatile boolean bajando, afuera;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        byte[] az = new byte[24];
        new SecureRandom().nextBytes(az);
        pase = Base64.encodeToString(az, Base64.URL_SAFE | Base64.NO_WRAP | Base64.NO_PADDING);
        cerebro = new Cerebro(new File(getFilesDir(), "cerebros"), motor());
        try {
            modelos = Cerebro.lista(new String(todo(getAssets().open("cerebros.txt"), 100000), U));
        } catch (Exception e) {
            modelos = new ArrayList<Cerebro.Modelo>();
        }
        web = new WebView(this);
        web.setBackgroundColor(0xFF231D44);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setAllowFileAccess(false);
        s.setAllowContentAccess(false);
        s.setGeolocationEnabled(false);
        s.setSaveFormData(false);
        s.setTextZoom(100);
        s.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
        web.setWebViewClient(new Cliente());
        web.addJavascriptInterface(new Puente(), "Android");
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
        // el margen va en un marco: WebView ignora el suyo, y el teclado quedaba encima de lo que se escribe
        final FrameLayout marco = new FrameLayout(this);
        marco.setBackgroundColor(0xFF231D44);
        marco.addView(web, new FrameLayout.LayoutParams(-1, -1));
        marco.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets i) {
                v.setPadding(0, 0, 0, i.getSystemWindowInsetBottom());
                float d = getResources().getDisplayMetrics().density;
                js("document.documentElement.style.setProperty('--arriba','" + Math.round(i.getSystemWindowInsetTop() / d) + "px')");
                return i.consumeSystemWindowInsets();
            }
        });
        setContentView(marco);
        web.loadUrl(CASA + "index.html");
    }

    /** Android solo deja ejecutar lo que viene en la carpeta de bibliotecas del APK. Los celulares con "dotprod" (casi todos desde 2018) usan el motor rápido. */
    private File motor() {
        String t = "";
        try {
            t = new String(todo(new FileInputStream("/proc/cpuinfo"), 200000), U);
        } catch (Exception e) {
            // queda el común
        }
        boolean r = t.contains("asimddp") && t.contains("asimdhp");
        for (String l : t.split("\n")) if (l.startsWith("Features") && !l.contains("asimddp")) r = false;     // todos los núcleos tienen que saberlo
        return new File(getApplicationInfo().nativeLibraryDir, r ? "libcerebro-rapido.so" : "libcerebro.so");
    }

    /** El cerebro ocupa más de 1 GB: si la app queda atrás un rato o a Android le falta memoria, se apaga. Vuelve a cargar solo en el próximo pedido. */
    @Override
    protected void onStop() {
        super.onStop();
        afuera = true;
        web.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (afuera && System.currentTimeMillis() - cerebro.ultimoUso > 100000) soltar();
            }
        }, 120000);
    }

    @Override
    protected void onStart() {
        super.onStart();
        afuera = false;
    }

    @Override
    public void onTrimMemory(int nivel) {
        super.onTrimMemory(nivel);
        if (nivel >= 60) soltar();
    }

    private void soltar() {
        if (!hiloPensar.isShutdown()) hiloPensar.execute(new Runnable() {
            @Override
            public void run() {
                if (afuera) cerebro.apagar();
            }
        });
    }

    private void despierta(final boolean si) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (si) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
        });
    }

    private long ram() {
        ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
        ((ActivityManager) getSystemService(Context.ACTIVITY_SERVICE)).getMemoryInfo(m);
        return m.totalMem / 1048576;
    }

    private boolean red() {
        try {
            ConnectivityManager c = (ConnectivityManager) getSystemService(CONNECTIVITY_SERVICE);
            NetworkCapabilities n = c.getNetworkCapabilities(c.getActiveNetwork());
            return n != null && n.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) && n.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED);
        } catch (Exception e) {
            return true;                                                       // ante la duda se prueba
        }
    }

    private Cerebro.Modelo modelo(String id) {
        for (Cerebro.Modelo m : modelos) if (m.id.equals(id)) return m;
        return null;
    }

    private android.content.SharedPreferences pref() {
        return getSharedPreferences("octopus", 0);
    }

    /** El que eligió el dueño, si está; si no, el más grande de los bajados que entre en esta memoria. */
    private Cerebro.Modelo elegido() {
        Cerebro.Modelo e = modelo(pref().getString("cerebro", ""));
        if (e != null && cerebro.esta(e)) return e;
        e = null;
        for (Cerebro.Modelo m : modelos) if (cerebro.esta(m) && Cerebro.entra(m, ram()) && (e == null || m.mb > e.mb)) e = m;
        return e;
    }

    private int nucleos(Cerebro.Modelo m) {
        try {
            return new JSONObject(pref().getString("medido_" + m.id, "{}")).getInt("nucleos");
        } catch (Exception e) {
            return Cerebro.nucleos()[0];
        }
    }

    private class Avisa implements Cerebro.Oyente {
        final String id;

        Avisa(String id) {
            this.id = id;
        }

        @Override
        public void avance(String que, long van, long total) {
            js("octoBajada(" + JSONObject.quote(id) + "," + JSONObject.quote(que) + "," + van + "," + total + ")");
        }

        @Override
        public void parcial(String t) {
        }
    }

    @Override
    protected void onDestroy() {
        cerebro.frenar = true;
        cerebro.frenarPensar();
        cerebro.apagar();
        hiloBajar.shutdownNow();
        hiloPensar.shutdownNow();
        hilos.shutdownNow();
        web.destroy();
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        web.evaluateJavascript("window.octoAtras?octoAtras():false", new ValueCallback<String>() {
            @Override
            public void onReceiveValue(String v) {
                if (!"true".equals(v)) moveTaskToBack(true);
            }
        });
    }

    @Override
    protected void onActivityResult(int que, int res, Intent d) {
        super.onActivityResult(que, res, d);
        if (que != DICTAR || res != RESULT_OK || d == null) return;
        ArrayList<String> t = d.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS);
        if (t != null && !t.isEmpty()) js("octoDictado(" + JSONObject.quote(t.get(0)) + ")");
    }

    private void js(final String t) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                web.evaluateJavascript(t, null);
            }
        });
    }

    static byte[] todo(InputStream i, int max) throws Exception {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        byte[] b = new byte[16384];
        int n;
        while ((n = i.read(b)) > 0) {
            o.write(b, 0, n);
            if (o.size() > max) throw new Exception("demasiado grande");
        }
        i.close();
        return o.toByteArray();
    }

    /** Solo los archivos de la app: cualquier otra dirección se corta acá. */
    private class Cliente extends WebViewClient {
        @Override
        public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest r) {
            String u = r.getUrl().toString();
            if (u.startsWith("data:") || u.startsWith("blob:")) return null;
            String n = u.startsWith(CASA) ? u.substring(CASA.length()) : "";
            HashMap<String, String> cab = new HashMap<String, String>();
            cab.put("Cache-Control", "no-store");
            try {
                if (!n.matches("[a-z0-9-]+\\.(html|css|js|svg|jpg|ttf)")) throw new Exception("no");
                byte[] b = todo(getAssets().open("web/" + n), 8000000);
                if (n.equals("index.html")) b = new String(b, U).replace("__PASE__", pase).getBytes(U);
                String t = n.endsWith("html") ? "text/html" : n.endsWith("css") ? "text/css" : n.endsWith("js") ? "text/javascript" : n.endsWith("svg") ? "image/svg+xml" : n.endsWith("jpg") ? "image/jpeg" : "font/ttf";
                return new WebResourceResponse(t, "utf-8", 200, "OK", cab, new ByteArrayInputStream(b));
            } catch (Exception e) {
                return new WebResourceResponse("text/plain", "utf-8", 404, "No", cab, new ByteArrayInputStream(new byte[0]));
            }
        }

        // sin @Override: existe desde Android 7 y la biblioteca con que se compila es la 6
        public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
            return true;                                        // la pantalla no navega a ningún lado
        }
    }

    private SecretKey llave() throws Exception {
        KeyStore k = KeyStore.getInstance("AndroidKeyStore");
        k.load(null);
        if (!k.containsAlias("octopus")) {
            KeyGenerator g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
            g.init(new KeyGenParameterSpec.Builder("octopus", KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                    .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
            g.generateKey();
        }
        return (SecretKey) k.getKey("octopus", null);
    }

    private String clave() {
        try {
            String t = getSharedPreferences("octopus", 0).getString("clave", "");
            if (t.isEmpty()) return "";
            byte[] b = Base64.decode(t, Base64.NO_WRAP);
            Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
            c.init(Cipher.DECRYPT_MODE, llave(), new GCMParameterSpec(128, b, 0, 12));
            return new String(c.doFinal(b, 12, b.length - 12), U);
        } catch (Exception e) {
            return "";
        }
    }

    public class Puente {
        private boolean mal(String p) {
            return !pase.equals(p);
        }

        @JavascriptInterface
        public boolean hayClave(String p) {
            return !mal(p) && !clave().isEmpty();
        }

        @JavascriptInterface
        public boolean guardarClave(String p, String k) {
            if (mal(p)) return false;
            if (k.isEmpty()) {
                getSharedPreferences("octopus", 0).edit().remove("clave").apply();
                return true;
            }
            if (!k.matches("gsk_[A-Za-z0-9]{20,200}")) return false;
            try {
                Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
                c.init(Cipher.ENCRYPT_MODE, llave());
                byte[] iv = c.getIV(), d = c.doFinal(k.getBytes(U)), t = new byte[iv.length + d.length];
                System.arraycopy(iv, 0, t, 0, iv.length);
                System.arraycopy(d, 0, t, iv.length, d.length);
                return getSharedPreferences("octopus", 0).edit().putString("clave", Base64.encodeToString(t, Base64.NO_WRAP)).commit();
            } catch (Exception e) {
                return false;
            }
        }

        /** Le manda el pedido a Groq y contesta con octoRespuesta(id, código, texto). */
        @JavascriptInterface
        public void pedir(String p, final int id, final String cuerpo) {
            if (mal(p) || cuerpo.length() > 400000) return;
            hilos.execute(new Runnable() {
                @Override
                public void run() {
                    int cod = 0;
                    String t = "";
                    HttpURLConnection c = null;
                    try {
                        c = (HttpURLConnection) new URL("https://api.groq.com/openai/v1/chat/completions").openConnection();
                        if (!red()) throw new Exception("sin internet");
                        c.setConnectTimeout(8000);
                        c.setReadTimeout(120000);
                        c.setInstanceFollowRedirects(false);
                        c.setRequestMethod("POST");
                        c.setDoOutput(true);
                        c.setRequestProperty("Content-Type", "application/json");
                        c.setRequestProperty("Authorization", "Bearer " + clave());
                        OutputStream o = c.getOutputStream();
                        o.write(cuerpo.getBytes(U));
                        o.close();
                        cod = c.getResponseCode();
                        InputStream i = cod >= 400 ? c.getErrorStream() : c.getInputStream();
                        t = i == null ? "" : new String(todo(i, 4000000), U);
                    } catch (Exception e) {
                        t = "";
                    } finally {
                        if (c != null) c.disconnect();
                    }
                    js("octoRespuesta(" + id + "," + cod + "," + JSONObject.quote(t) + ")");
                }
            });
        }

        /* ---------- el cerebro de adentro ---------- */
        @JavascriptInterface
        public boolean conRed(String p) {
            return !mal(p) && red();
        }

        /** ¿Está enchufado y fresco? Solo entonces practica. */
        @JavascriptInterface
        public boolean cargando(String p) {
            if (mal(p)) return false;
            Intent b = registerReceiver(null, new android.content.IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            return b != null && b.getIntExtra("plugged", 0) != 0 && b.getIntExtra("temperature", 0) < 400;
        }

        @JavascriptInterface
        public String cerebros(String p) {
            if (mal(p)) return "{}";
            try {
                JSONObject o = new JSONObject();
                JSONArray l = new JSONArray();
                long r = ram();
                for (Cerebro.Modelo m : modelos)
                    l.put(new JSONObject().put("id", m.id).put("mb", m.mb).put("para", m.para).put("esta", cerebro.esta(m)).put("bajado", cerebro.bajado(m) / 1048576).put("entra", Cerebro.entra(m, r)).put("medido", new JSONObject(pref().getString("medido_" + m.id, "{}"))));
                Cerebro.Modelo e = elegido();
                boolean motor = Build.SUPPORTED_64_BIT_ABIS.length > 0 && cerebroSirve();
                return o.put("lista", l).put("recomendado", motor ? Cerebro.recomendado(r) : "").put("elegido", e == null || !motor ? "" : e.id).put("motor", motor).put("bajando", bajando).put("libres", getFilesDir().getUsableSpace() / 1048576).toString();
            } catch (Exception e) {
                return "{}";
            }
        }

        private boolean cerebroSirve() {
            return motor().canExecute();
        }

        /* ---------- la biblioteca sin internet ---------- */
        private File zim() {
            return new File(getApplicationInfo().nativeLibraryDir, "libbiblioteca.so");
        }

        private File libros() {
            return new File(getFilesDir(), "enciclopedia");
        }

        /** Los archivos para buscar. La documentación de Python viene en el APK: la primera vez se saca afuera, que el buscador la lee del disco. */
        private List<String> archivos() {
            List<String> l = new ArrayList<String>();
            File d = libros(), py = new File(d, "python-es.zim");
            d.mkdirs();
            try {
                InputStream i = getAssets().open("python-es.zim");
                if (py.length() != i.available()) {
                    File t = new File(d, "python-es.tmp");
                    FileOutputStream o = new FileOutputStream(t);
                    byte[] b = new byte[131072];
                    int n;
                    while ((n = i.read(b)) > 0) o.write(b, 0, n);
                    o.close();
                    t.renameTo(py);
                }
                i.close();
            } catch (Exception e) {
                // sin documentación: se busca en el resto
            }
            boolean grande = false;
            for (String n : d.list()) grande |= n.startsWith("wikipedia_es_top_nopic") && n.endsWith(".zim");
            for (String n : d.list()) if (n.endsWith(".zim") && !(grande && n.startsWith("wikipedia_es_top_mini"))) l.add(new File(d, n).getPath());
            return l;
        }

        @JavascriptInterface
        public String biblioteca(String p) {
            if (mal(p)) return "[]";
            JSONArray a = new JSONArray();
            try {
                String[] l = libros().list();
                if (l != null) for (String n : l) if (n.startsWith("wikipedia")) a.put(new JSONObject().put("nombre", n).put("mb", new File(libros(), n).length() / 1000000));
            } catch (Exception e) {
                // vacía
            }
            return a.toString();
        }

        /** Un JSON por renglón, con el título y lo que responde a la pregunta. */
        @JavascriptInterface
        public void buscarBiblioteca(String p, final int id, final String q, final int letras) {
            if (mal(p) || q.length() > 500) return;
            hilos.execute(new Runnable() {
                @Override
                public void run() {
                    List<String> d = new ArrayList<String>();
                    d.add("buscar");
                    d.add("2");
                    d.add("" + letras);
                    d.add(q);
                    d.addAll(archivos());
                    js("octoRespuesta(" + id + ",200," + JSONObject.quote(d.size() < 5 ? "" : Cerebro.biblioteca(zim(), d.toArray(new String[0]))) + ")");
                }
            });
        }

        @JavascriptInterface
        public void leerArticulo(String p, final int id, final String ruta, final String archivo) {
            if (mal(p) || !archivos().contains(archivo)) return;
            hilos.execute(new Runnable() {
                @Override
                public void run() {
                    js("octoRespuesta(" + id + ",200," + JSONObject.quote(Cerebro.biblioteca(zim(), "leer", "60000", ruta, archivo)) + ")");
                }
            });
        }

        @JavascriptInterface
        public void bajarBiblioteca(String p, final String cual) {
            if (mal(p) || bajando || !(cual.equals("mini") || cual.equals("nopic"))) return;
            bajando = true;
            despierta(true);
            hiloBajar.execute(new Runnable() {
                @Override
                public void run() {
                    String r = cerebro.bajarBiblioteca("https://download.kiwix.org/zim/wikipedia/", "wikipedia_es_top_" + cual, libros(), new Avisa("bib-" + cual));
                    bajando = false;
                    despierta(false);
                    js("octoBajada(\"bib-" + cual + "\"," + JSONObject.quote(r.isEmpty() ? "listo" : "error: " + r) + ",0,0)");
                }
            });
        }

        @JavascriptInterface
        public void borrarBiblioteca(String p, String n) {
            if (!mal(p) && !bajando && n.matches("wikipedia[a-z0-9_-]+\\.zim(\\.parte)?")) new File(libros(), n).delete();
        }

        /** Baja, comprueba la huella y mide. Contesta con octoBajada(id, "listo" o "error: por qué", 0, 0). */
        @JavascriptInterface
        public void bajarCerebro(String p, final String id) {
            final Cerebro.Modelo m = mal(p) ? null : modelo(id);
            if (m == null || bajando) return;
            bajando = true;
            despierta(true);
            hiloBajar.execute(new Runnable() {
                @Override
                public void run() {
                    String r = cerebro.bajar(m, new Avisa(id));
                    if (r.isEmpty()) pref().edit().putString("cerebro", id).commit();
                    bajando = false;
                    if (r.isEmpty()) medir(m);
                    else despierta(false);
                    js("octoBajada(" + JSONObject.quote(id) + "," + JSONObject.quote(r.isEmpty() ? "listo" : "error: " + r) + ",0,0)");
                }
            });
        }

        private void medir(final Cerebro.Modelo m) {
            despierta(true);
            try {
                hiloPensar.submit(new Runnable() {
                    @Override
                    public void run() {
                        cerebro.frenar = false;
                        double[] v = cerebro.medir(m, new Avisa(m.id));
                        if (v != null) pref().edit().putString("medido_" + m.id, "{\"nucleos\":" + (int) v[0] + ",\"lee\":" + v[1] + ",\"escribe\":" + v[2] + "}").commit();
                    }
                }).get();
            } catch (Exception e) {
                // sin medida: se usa igual
            }
            despierta(false);
        }

        @JavascriptInterface
        public void medirCerebro(String p, final String id) {
            final Cerebro.Modelo m = mal(p) ? null : modelo(id);
            if (m == null || bajando || !cerebro.esta(m)) return;
            hiloBajar.execute(new Runnable() {
                @Override
                public void run() {
                    medir(m);
                    js("octoBajada(" + JSONObject.quote(id) + ",\"listo\",0,0)");
                }
            });
        }

        @JavascriptInterface
        public void frenarBajada(String p) {
            if (!mal(p)) cerebro.frenar = true;
        }

        @JavascriptInterface
        public void usarCerebro(String p, String id) {
            if (!mal(p) && modelo(id) != null) pref().edit().putString("cerebro", id).commit();
        }

        @JavascriptInterface
        public void borrarCerebro(String p, String id) {
            final Cerebro.Modelo m = mal(p) || bajando ? null : modelo(id);
            if (m != null) cerebro.borrar(m);
        }

        /** Le pregunta al cerebro de adentro. Va contando con octoParcial(id, texto) y termina con octoRespuesta(id, código, {"texto","tiempos"}). */
        @JavascriptInterface
        public void pensar(String p, final int id, final String cuerpo) {
            if (mal(p) || cuerpo.length() > 100000) return;
            hiloPensar.execute(new Runnable() {
                @Override
                public void run() {
                    Cerebro.Modelo m = elegido();
                    String[] r;
                    String e = m == null ? "No hay un cerebro bajado." : "";
                    if (m != null && !cerebro.prendido()) js("octoParcial(" + id + ",null)");
                    if (m != null) e = cerebro.prender(m, nucleos(m));
                    r = !e.isEmpty() ? new String[]{"0", e, "{}"} : cerebro.pensar(cuerpo, new Cerebro.Oyente() {
                        @Override
                        public void avance(String que, long van, long total) {
                        }

                        @Override
                        public void parcial(String t) {
                            js("octoParcial(" + id + "," + JSONObject.quote(t) + ")");
                        }
                    });
                    js("octoRespuesta(" + id + "," + r[0] + "," + JSONObject.quote("{\"texto\":" + JSONObject.quote(r[1]) + ",\"m\":" + r[2] + "}") + ")");
                }
            });
        }

        @JavascriptInterface
        public void frenarPensar(String p) {
            if (!mal(p)) cerebro.frenarPensar();
        }

        private File archivo(String n) throws Exception {
            if (!n.matches("[a-z0-9_]{1,60}")) throw new Exception("nombre");
            return new File(getFilesDir(), n + ".json");
        }

        @JavascriptInterface
        public String leer(String p, String n) {
            if (mal(p)) return "";
            try {
                return new String(todo(new FileInputStream(archivo(n)), 20000000), U);
            } catch (Exception e) {
                return "";
            }
        }

        @JavascriptInterface
        public boolean guardar(String p, String n, String t) {
            if (mal(p)) return false;
            try {
                File f = archivo(n), x = new File(f.getPath() + ".tmp");
                if (t.isEmpty()) return f.delete();
                FileOutputStream o = new FileOutputStream(x);
                o.write(t.getBytes(U));
                o.getFD().sync();
                o.close();
                return x.renameTo(f);
            } catch (Exception e) {
                return false;
            }
        }

        @JavascriptInterface
        public String equipo(String p) {
            if (mal(p)) return "{}";
            ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
            ((ActivityManager) getSystemService(Context.ACTIVITY_SERVICE)).getMemoryInfo(m);
            boolean termux = getPackageManager().getLaunchIntentForPackage("com.termux") != null;
            return "{\"modelo\":" + JSONObject.quote(Build.MANUFACTURER + " " + Build.MODEL) + ",\"android\":" + JSONObject.quote(Build.VERSION.RELEASE) + ",\"mb\":" + m.totalMem / 1048576
                    + ",\"nucleos\":" + Runtime.getRuntime().availableProcessors() + ",\"termux\":" + termux + "}";
        }

        @JavascriptInterface
        public void dictar(String p) {
            if (mal(p)) return;
            Intent i = new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH);
            i.putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM);
            i.putExtra(RecognizerIntent.EXTRA_LANGUAGE, "es-AR");
            try {
                startActivityForResult(i, DICTAR);
            } catch (Exception e) {
                js("octoAviso('Este celular no tiene dictado por voz.')");
            }
        }

        /** Una planilla que el dueño aceptó guardar: va a Descargas/OCTOPUS. */
        @JavascriptInterface
        public boolean guardarExcel(String p, String nombre, String datos) {
            if (mal(p) || Build.VERSION.SDK_INT < 29 || nombre == null || !nombre.matches("[\\p{L}\\p{N} _-]{1,60}\\.xlsx") || datos == null || datos.length() > 12000000) return false;
            try {
                ContentValues v = new ContentValues();
                v.put("_display_name", nombre);
                v.put("mime_type", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet");
                v.put("relative_path", "Download/OCTOPUS/");
                Uri u = getContentResolver().insert(Uri.parse("content://media/external/downloads"), v);
                OutputStream o = getContentResolver().openOutputStream(u);
                o.write(android.util.Base64.decode(datos, 0));
                o.close();
                return true;
            } catch (Exception e) {
                return false;
            }
        }

        /** Lo último copiado, solo si parece una clave de Groq: el resto del portapapeles no se toca. */
        @JavascriptInterface
        public boolean copiar(String p, String t) {
            if (mal(p) || t == null || t.length() > 200000) return false;
            try {
                ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("OCTOPUS", t));
                return true;
            } catch (Exception e) {
                return false;
            }
        }

        @JavascriptInterface
        public String claveCopiada(String p) {
            if (mal(p)) return "";
            try {
                ClipData c = ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).getPrimaryClip();
                String t = c == null || c.getItemCount() == 0 ? "" : String.valueOf(c.getItemAt(0).coerceToText(Principal.this)).trim();
                return t.matches("gsk_[A-Za-z0-9]{20,200}") ? t : "";
            } catch (Exception e) {
                return "";
            }
        }

        @JavascriptInterface
        public void abrir(String p, String que) {
            if (mal(p)) return;
            Intent i = null;
            if (que.equals("groq")) i = new Intent(Intent.ACTION_VIEW, Uri.parse("https://console.groq.com/keys"));
            if (que.equals("termux")) i = getPackageManager().getLaunchIntentForPackage("com.termux");
            if (que.equals("bajar-termux")) i = new Intent(Intent.ACTION_VIEW, Uri.parse("https://f-droid.org/packages/com.termux/"));
            if (que.equals("bajar-x11")) i = new Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/termux/termux-x11/releases"));
            try {
                if (i != null) startActivity(i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            } catch (Exception e) {
                js("octoAviso('No lo pude abrir.')");
            }
        }

        /** Deja el instalador del escritorio Linux en Descargas/OCTOPUS y copia el comando para pegar en Termux. */
        @JavascriptInterface
        public boolean prepararLinux(String p, String comando) {
            if (mal(p) || Build.VERSION.SDK_INT < 29) return false;
            try {
                Uri d = Uri.parse("content://media/external/downloads");
                /* una carpeta por versión: Android no deja pisar archivos de una instalación anterior y los guardaría como «nombre (1)» */
                String c = "Download/OCTOPUS-" + getPackageManager().getPackageInfo(getPackageName(), 0).versionName + "/";
                for (String n : getAssets().list("linux")) {
                    getContentResolver().delete(d, "relative_path=? AND _display_name=?", new String[]{c, n});
                    ContentValues v = new ContentValues();
                    v.put("_display_name", n);
                    v.put("mime_type", "application/octet-stream");
                    v.put("relative_path", c);
                    Uri u = getContentResolver().insert(d, v);
                    OutputStream o = getContentResolver().openOutputStream(u);
                    o.write(todo(getAssets().open("linux/" + n), 50000000));
                    o.close();
                }
                ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("OCTOPUS", comando.replace("Download/OCTOPUS/", c)));
                return true;
            } catch (Exception e) {
                return false;
            }
        }
    }
}
