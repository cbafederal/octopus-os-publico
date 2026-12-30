package ar.octopus.celular;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;
import java.nio.charset.Charset;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.List;

/**
 * El cerebro que piensa adentro del celular: baja el modelo una vez, levanta el motor (llama.cpp) y le pregunta.
 * No usa nada de Android, así se prueba entero en la PC (tests/celular-cerebro). Los modelos y sus huellas son los de infer/cerebros.txt.
 *  - Del motor solo se habla en 127.0.0.1, en un puerto al azar y con una contraseña nueva cada vez: las otras apps no lo pueden usar.
 *  - Un modelo se usa recién cuando su huella SHA-256 dio igual.
 */
public class Cerebro {
    static final Charset U = Charset.forName("UTF-8");
    static final int[] ESPERAS = {2, 5, 10, 20, 30};

    public static class Modelo {
        public String id, archivo, sha, url, para;
        public int mb, ram;
    }

    public interface Oyente {
        /** Bytes que ya están y total; 'que': bajando, esperando (se cortó), comprobando. */
        void avance(String que, long van, long total);

        void parcial(String texto);
    }

    private final File casa, motor;
    volatile boolean frenar, frenarPensar;
    private Process proceso;
    private int puerto;
    private String pase = "", cargado = "";
    private volatile Socket hablando;
    public volatile long ultimoUso;

    public Cerebro(File casa, File motor) {
        this.casa = casa;
        this.motor = motor;
        casa.mkdirs();
    }

    /** Los que sirven para un celular: de un solo archivo. El de 7.000 millones no entra ni tiene sentido acá. */
    public static List<Modelo> lista(String t) {
        List<Modelo> l = new ArrayList<Modelo>();
        for (String r : t.split("\n")) {
            String[] c = r.split("\t");
            if (r.startsWith("#") || c.length < 8 || c[0].equals("grande")) continue;
            Modelo m = new Modelo();
            m.id = c[0];
            m.mb = Integer.parseInt(c[1]);
            m.ram = Integer.parseInt(c[2]);
            m.archivo = c[4];
            m.sha = c[5];
            m.url = c[6];
            m.para = c[7];
            l.add(m);
        }
        return l;
    }

    /** Android usa cerca de la mitad de la RAM. El mediano entra en 8 GB pero va lento: se ofrece, no se elige solo hasta los 10 GB. */
    public static String recomendado(long ramMb) {
        return ramMb >= 10000 ? "mediano" : ramMb >= 3400 ? "chico" : ramMb >= 1700 ? "mini" : "";
    }

    public static boolean entra(Modelo m, long ramMb) {
        return ramMb >= 1700 && m.mb * 1.35 + 2200 <= ramMb || m.id.equals("mini") && ramMb >= 1700 || m.id.equals("chico") && ramMb >= 3400;
    }

    public File archivo(Modelo m) {
        return new File(casa, m.archivo);
    }

    private File parte(Modelo m) {
        return new File(casa, m.archivo + ".parte");
    }

    public boolean esta(Modelo m) {
        return archivo(m).isFile();
    }

    public long bajado(Modelo m) {
        return esta(m) ? archivo(m).length() : parte(m).length();
    }

    public void borrar(Modelo m) {
        if (cargado.startsWith(m.archivo)) apagar();
        archivo(m).delete();
        parte(m).delete();
    }

    /* ---------- bajar: sigue desde donde quedó, aunque se corte internet, se cierre la app o se apague el celular ---------- */
    static HttpURLConnection abrir(String u, long desde) throws IOException {
        for (int i = 0; i < 6; i++) {
            URL x = new URL(u);
            if (!x.getProtocol().equals("https") && !x.getHost().equals("127.0.0.1")) throw new IOException("dirección rara");
            HttpURLConnection c = (HttpURLConnection) x.openConnection();
            c.setConnectTimeout(15000);
            c.setReadTimeout(30000);
            c.setInstanceFollowRedirects(false);
            c.setRequestProperty("User-Agent", "OCTOPUS-CELULAR");
            c.setRequestProperty("Accept-Encoding", "identity");
            if (desde > 0) c.setRequestProperty("Range", "bytes=" + desde + "-");
            int cod = c.getResponseCode();
            if (cod != 301 && cod != 302 && cod != 303 && cod != 307 && cod != 308) return c;
            String l = c.getHeaderField("Location");
            c.disconnect();
            if (l == null) throw new IOException("sin destino");
            u = new URL(x, l).toString();
        }
        throw new IOException("muchas vueltas");
    }

    /** "" si quedó bajado y comprobado; si no, por qué no. */
    public String bajar(Modelo m, Oyente o) {
        return bajar(m.url, m.sha, archivo(m), o);
    }

    public String bajar(String url, String sha, File fin, Oyente o) {
        frenar = false;
        if (fin.isFile()) return "";
        File p = new File(fin.getPath() + ".parte");
        int fallas = 0, malas = 0;
        long total = 0;
        while (true) {
            if (frenar) return "Frenado. Lo que ya bajó queda guardado.";
            long van = p.length();
            HttpURLConnection c = null;
            try {
                c = abrir(url, van);
                int cod = c.getResponseCode();
                if (cod == 416 && van > 0) total = van;                       // ya estaba entero
                else if (cod == 200 || cod == 206) {
                    if (cod == 200) van = 0;                                 // el sitio no sabe seguir: desde cero
                    long falta = c.getContentLength() >= 0 || c.getHeaderField("Content-Length") != null ? Long.parseLong(c.getHeaderField("Content-Length")) : -1;
                    total = falta < 0 ? 0 : van + falta;
                    if (falta > 0 && fin.getParentFile().getUsableSpace() < falta + 300L * 1048576) return "No hay lugar: hacen falta " + (falta / 1048576 + 300) + " MB libres.";
                    InputStream i = c.getInputStream();
                    FileOutputStream f = new FileOutputStream(p, cod == 206);
                    byte[] b = new byte[131072];
                    long aviso = 0;
                    int n;
                    try {
                        while ((n = i.read(b)) > 0) {
                            f.write(b, 0, n);
                            van += n;
                            fallas = 0;
                            if (frenar) return "Frenado. Lo que ya bajó queda guardado.";
                            long t = System.currentTimeMillis();
                            if (t - aviso > 400) {
                                aviso = t;
                                o.avance("bajando", van, total);
                            }
                        }
                        f.getFD().sync();
                    } finally {
                        f.close();
                        i.close();
                    }
                    if (total > 0 && van < total) throw new IOException("se cortó");
                } else if (cod == 404 || cod == 401 || cod == 403) return "La página del archivo no lo entrega (" + cod + ").";
                else throw new IOException("código " + cod);
                o.avance("comprobando", van, total);
                if (huella(p).equals(sha)) return p.renameTo(fin) ? "" : "No lo pude guardar.";
                p.delete();
                if (++malas >= 2) return "Bajó dos veces y la huella no coincide: no lo uso.";
            } catch (Exception e) {
                String t = String.valueOf(e.getMessage());
                if (t.contains("ENOSPC") || t.contains("No space")) return "Se llenó el celular. Hacé lugar y tocá Seguir.";
                o.avance("esperando", p.length(), total);
                int seg = ESPERAS[Math.min(fallas++, ESPERAS.length - 1)];
                if (fallas > 40) return "No hay internet hace rato. Lo que ya bajó queda guardado: tocá Seguir cuando vuelva.";
                for (int i = 0; i < seg * 5 && !frenar; i++) dormir(200);
            } finally {
                if (c != null) c.disconnect();
            }
        }
    }

    /* ---------- la biblioteca: archivos de Kiwix que lee octo-zim (biblioteca/octo-zim.c) ---------- */
    private static String traer(String u) throws IOException {
        HttpURLConnection c = abrir(u, 0);
        try {
            if (c.getResponseCode() != 200) throw new IOException("código " + c.getResponseCode());
            InputStream i = c.getInputStream();
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[16384];
            int n;
            while ((n = i.read(b)) > 0 && o.size() < 20000000) o.write(b, 0, n);
            return new String(o.toByteArray(), U);
        } finally {
            c.disconnect();
        }
    }

    /** Kiwix renueva el archivo cada tantos meses y le cambia la fecha del nombre: {el más nuevo, su huella, que publica al lado}. */
    static String[] ultima(String pagina, String nombre) throws IOException {
        java.util.regex.Matcher m = java.util.regex.Pattern.compile(java.util.regex.Pattern.quote(nombre) + "_\\d{4}-\\d{2}\\.zim(?=[\"'<])").matcher(traer(pagina));
        String n = "";
        while (m.find()) if (m.group().compareTo(n) > 0) n = m.group();
        if (n.isEmpty()) throw new IOException("no está en la página de Kiwix");
        String h = traer(pagina + n + ".sha256").trim();
        if (!h.matches("(?s)[0-9a-f]{64}\\b.*")) throw new IOException("Kiwix no dio la huella");
        return new String[]{n, h.substring(0, 64)};
    }

    /** Baja la edición más nueva y saca la anterior. "" si quedó. */
    public String bajarBiblioteca(String pagina, String nombre, File carpeta, Oyente o) {
        carpeta.mkdirs();
        String[] u;
        try {
            u = ultima(pagina, nombre);
        } catch (IOException e) {
            return "No pude llegar a la página de Kiwix (" + e.getMessage() + "). ¿Hay internet?";
        }
        for (File f : carpeta.listFiles()) if (f.getName().startsWith(nombre + "_") && f.getName().endsWith(".parte") && !f.getName().equals(u[0] + ".parte")) f.delete();
        String r = bajar(pagina + u[0], u[1], new File(carpeta, u[0]), o);
        if (r.isEmpty()) for (File f : carpeta.listFiles()) if (f.getName().startsWith(nombre + "_") && !f.getName().equals(u[0])) f.delete();
        return r;
    }

    /** Corre octo-zim con los datos por la entrada. Devuelve lo que imprime (un JSON por renglón), o "" si falla. */
    public static String biblioteca(File zim, String... datos) {
        try {
            Process p = new ProcessBuilder(zim.getPath()).start();
            StringBuilder s = new StringBuilder();
            for (String d : datos) s.append(d.replace('\n', ' ').replace('\r', ' ')).append('\n');
            OutputStream e = p.getOutputStream();
            e.write(s.toString().getBytes(U));
            e.close();
            InputStream i = p.getInputStream();
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[8192];
            int n;
            while ((n = i.read(b)) > 0) if (o.size() < 2000000) o.write(b, 0, n);
            return p.waitFor() == 0 ? new String(o.toByteArray(), U) : "";
        } catch (Exception x) {
            return "";
        }
    }

    static String huella(File f) throws Exception {
        MessageDigest d = MessageDigest.getInstance("SHA-256");
        InputStream i = new FileInputStream(f);
        byte[] b = new byte[1048576];
        int n;
        while ((n = i.read(b)) > 0) d.update(b, 0, n);
        i.close();
        StringBuilder s = new StringBuilder();
        for (byte x : d.digest()) s.append(String.format("%02x", x));
        return s.toString();
    }

    static void dormir(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    /* ---------- el motor ---------- */
    /** Cuántos núcleos rápidos hay: con los lentos mezclados suele ir peor. Se prueban varias cantidades y queda la mejor. */
    public static int[] nucleos() {
        int n = Runtime.getRuntime().availableProcessors();
        long max = 0;
        long[] v = new long[n];
        for (int i = 0; i < n; i++) {
            try {
                InputStream f = new FileInputStream("/sys/devices/system/cpu/cpu" + i + "/cpufreq/cpuinfo_max_freq");
                byte[] b = new byte[32];
                int k = f.read(b);
                f.close();
                v[i] = Long.parseLong(new String(b, 0, k, U).trim());
            } catch (Exception e) {
                v[i] = 0;
            }
            max = Math.max(max, v[i]);
        }
        int rapidos = 0;
        for (long x : v) if (x * 10 >= max * 9) rapidos++;
        List<Integer> l = new ArrayList<Integer>();
        for (int x : new int[]{rapidos, 4, 6, n}) {
            x = Math.max(1, Math.min(x, Math.min(n, 8)));
            if (!l.contains(x)) l.add(x);
        }
        int[] r = new int[l.size()];
        for (int i = 0; i < r.length; i++) r[i] = l.get(i);
        return r;
    }

    private boolean vivo() {
        if (proceso == null) return false;
        try {
            proceso.exitValue();
            return false;
        } catch (IllegalThreadStateException e) {
            return true;
        }
    }

    /** Hay que vaciar lo que cuenta el motor o se traba. Queda el principio, por si no arranca. */
    private static void anotar(final InputStream i, final File f) {
        Thread t = new Thread() {
            @Override
            public void run() {
                try {
                    FileOutputStream o = new FileOutputStream(f);
                    byte[] b = new byte[4096];
                    long va = 0;
                    int n;
                    while ((n = i.read(b)) > 0) if ((va += n) < 200000) o.write(b, 0, n);
                    o.close();
                } catch (IOException e) {
                    // se cerró el motor
                }
            }
        };
        t.setDaemon(true);
        t.start();
    }

    /** "" si está listo para pensar; si no, por qué no. */
    public synchronized String prender(Modelo m, int hilos) {
        String k = m.archivo + "/" + hilos;
        ultimoUso = System.currentTimeMillis();
        if (vivo() && k.equals(cargado)) return "";
        apagar();
        if (!esta(m)) return "Ese cerebro no está bajado.";
        try {
            ServerSocket s = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"));
            puerto = s.getLocalPort();
            s.close();
            byte[] az = new byte[24];
            new SecureRandom().nextBytes(az);
            StringBuilder x = new StringBuilder();
            for (byte b : az) x.append(String.format("%02x", b));
            pase = x.toString();
            ProcessBuilder pb = new ProcessBuilder(motor.getPath(), "-m", archivo(m).getPath(), "--host", "127.0.0.1", "--port", "" + puerto, "-np", "1", "-c", "4096", "-t", "" + hilos,
                    "--no-webui", "--reasoning-budget", "0", "--chat-template-kwargs", "{\"enable_thinking\":false}", "-fit", "off");
            pb.environment().put("LLAMA_API_KEY", pase);                    // por el ambiente: la lista de procesos no la muestra
            pb.environment().put("HOME", casa.getPath());
            pb.environment().put("TMPDIR", casa.getPath());
            pb.directory(casa);
            pb.redirectErrorStream(true);
            proceso = pb.start();
            anotar(proceso.getInputStream(), new File(casa, "motor.log"));
            for (int i = 0; i < 600; i++) {
                if (!vivo()) return "El motor se cerró al cargar el cerebro (¿poca memoria libre?). Cerrá otras apps y probá de nuevo.";
                try {
                    if (pedir("GET", "/health", null, null).startsWith("200")) {
                        cargado = k;
                        return "";
                    }
                } catch (IOException e) {
                    // todavía no abrió
                }
                dormir(200);
            }
            apagar();
            return "El cerebro tardó demasiado en cargar.";
        } catch (Exception e) {
            apagar();
            return "No pude abrir el motor en este celular: " + e.getMessage();
        }
    }

    public synchronized void apagar() {
        cargado = "";
        if (proceso == null) return;
        proceso.destroy();
        for (int i = 0; i < 30 && vivo(); i++) dormir(100);
        if (vivo()) try {
            Process.class.getMethod("destroyForcibly").invoke(proceso);         // existe desde Android 8; la biblioteca con que se compila es la 6
        } catch (Exception e) {
            // no se puede más
        }
        proceso = null;
    }

    public boolean prendido() {
        return !cargado.isEmpty() && vivo();
    }

    public void frenarPensar() {
        frenarPensar = true;
        Socket s = hablando;
        if (s != null) try {
            s.close();
        } catch (IOException e) {
            // ya estaba cerrado
        }
    }

    private static String renglon(InputStream i) throws IOException {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        int c;
        while ((c = i.read()) >= 0 && c != '\n') if (c != '\r') o.write(c);
        if (c < 0 && o.size() == 0) return null;
        return new String(o.toByteArray(), U);
    }

    /** Un pedido HTTP a mano: "200 cuerpo". Android no deja usar http común con HttpURLConnection, y está bien que así siga para el resto. Con 'o', lee la respuesta a medida que sale. */
    private String pedir(String met, String ruta, String cuerpo, Oyente o) throws IOException {
        Socket s = new Socket();
        try {
            s.connect(new java.net.InetSocketAddress("127.0.0.1", puerto), 3000);
            s.setSoTimeout(met.equals("GET") ? 5000 : 600000);
            if (o != null) hablando = s;
            byte[] b = cuerpo == null ? new byte[0] : cuerpo.getBytes(U);
            OutputStream sal = s.getOutputStream();
            sal.write((met + " " + ruta + " HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + pase + "\r\nContent-Type: application/json\r\nContent-Length: " + b.length + "\r\nConnection: close\r\n\r\n").getBytes(U));
            sal.write(b);
            sal.flush();
            InputStream i = new java.io.BufferedInputStream(s.getInputStream());
            String r = renglon(i);
            if (r == null || r.length() < 12) throw new IOException("sin respuesta");
            String cod = r.substring(9, 12);
            boolean trozos = false;
            while ((r = renglon(i)) != null && !r.isEmpty()) if (r.toLowerCase().startsWith("transfer-encoding: chunked")) trozos = true;
            if (trozos) i = new Trozos(i);
            if (o != null && cod.equals("200")) return cod + " " + corriente(i, o);
            ByteArrayOutputStream t = new ByteArrayOutputStream();
            byte[] z = new byte[8192];
            int n;
            while ((n = i.read(z)) > 0) t.write(z, 0, n);
            return cod + " " + new String(t.toByteArray(), U);
        } finally {
            if (o != null) hablando = null;
            s.close();
        }
    }

    /** Junta lo que el motor va escribiendo. Devuelve el último mensaje (trae los tiempos) con el texto completo adelante, separados por un renglón con un 1. */
    private String corriente(InputStream i, Oyente o) throws IOException {
        StringBuilder t = new StringBuilder();
        String r, ult = "{}";
        long aviso = 0;
        while ((r = renglon(i)) != null) {
            if (frenarPensar) throw new IOException("frenado");
            if (!r.startsWith("data: ")) continue;
            r = r.substring(6);
            if (r.equals("[DONE]")) break;
            if (r.contains("\"timings\"")) ult = r;
            t.append(contenido(r));
            long h = System.currentTimeMillis();
            if (h - aviso > 250) {
                aviso = h;
                o.parcial(t.toString());
            }
        }
        return t + "\n\u0001\n" + ult;
    }

    /** El "content" de un pedacito de respuesta. A mano: org.json no está fuera de Android y esto tiene que poder probarse en la PC. */
    static String contenido(String j) {
        int d = j.indexOf("\"delta\"");
        int p = d < 0 ? -1 : j.indexOf("\"content\":\"", d);
        if (p < 0) return "";
        StringBuilder s = new StringBuilder();
        for (int i = p + 11; i < j.length(); i++) {
            char c = j.charAt(i);
            if (c == '"') break;
            if (c == '\\' && ++i < j.length()) {
                c = j.charAt(i);
                if (c == 'n') s.append('\n');
                else if (c == 't') s.append('\t');
                else if (c == 'r') s.append('\r');
                else if (c == 'b') s.append('\b');
                else if (c == 'f') s.append('\f');
                else if (c == 'u' && i + 4 < j.length()) {
                    s.append((char) Integer.parseInt(j.substring(i + 1, i + 5), 16));
                    i += 4;
                } else s.append(c);
            } else s.append(c);
        }
        return s.toString();
    }

    static class Trozos extends InputStream {
        private final InputStream i;
        private int queda;
        private boolean fin, primero = true;

        Trozos(InputStream i) {
            this.i = i;
        }

        @Override
        public int read() throws IOException {
            if (fin) return -1;
            if (queda == 0) {
                if (!primero) renglon(i);
                primero = false;
                String r = renglon(i);
                if (r == null) throw new IOException("se cortó");
                queda = Integer.parseInt(r.split(";")[0].trim(), 16);
                if (queda == 0) {
                    fin = true;
                    return -1;
                }
            }
            int c = i.read();
            if (c < 0) throw new IOException("se cortó");
            queda--;
            return c;
        }
    }

    /** Le pregunta al cerebro ya prendido. {código, texto, último mensaje con los tiempos}. Código 0: se frenó o se cayó. */
    public String[] pensar(String cuerpo, Oyente o) {
        frenarPensar = false;
        ultimoUso = System.currentTimeMillis();
        try {
            String r = pedir("POST", "/v1/chat/completions", cuerpo, o);
            String cod = r.substring(0, 3), t = r.substring(4);
            int k = t.indexOf("\n\u0001\n");
            return k < 0 ? new String[]{cod, t, "{}"} : new String[]{cod, t.substring(0, k), t.substring(k + 3)};
        } catch (Exception e) {
            return new String[]{"0", frenarPensar ? "frenado" : "El cerebro se cerró (¿poca memoria libre?).", "{}"};
        } finally {
            ultimoUso = System.currentTimeMillis();
        }
    }

    static double numero(String j, String k) {
        int p = j.indexOf("\"" + k + "\":");
        if (p < 0) return 0;
        int f = p + k.length() + 3, g = f;
        while (g < j.length() && "0123456789.eE+-".indexOf(j.charAt(g)) >= 0) g++;
        try {
            return Double.parseDouble(j.substring(f, g));
        } catch (Exception e) {
            return 0;
        }
    }

    /** Velocidad de verdad en este aparato: prueba varias cantidades de núcleos con un pedido típico y se queda con la que menos tarda. {núcleos, lee por segundo, escribe por segundo}, o null. */
    public double[] medir(Modelo m, Oyente o) {
        double[] mejor = null;
        double mejorT = 1e9;
        StringBuilder p = new StringBuilder("Esta es la lista de cosas del negocio: ");
        for (int i = 1; i <= 24; i++) p.append("producto número ").append(i).append(", ");
        int[] n = nucleos();
        for (int k = 0; k < n.length; k++) {
            o.avance("midiendo", k, n.length);
            if (frenar) return mejor;
            if (!prender(m, n[k]).isEmpty()) continue;
            String[] r = pensar("{\"stream\":true,\"temperature\":0,\"max_tokens\":32,\"messages\":[{\"role\":\"user\",\"content\":\"" + p + "contame un cuento largo con todo eso.\"}]}", o);
            double lee = numero(r[2], "prompt_per_second"), esc = numero(r[2], "predicted_per_second");
            if (!r[0].equals("200") || lee <= 0 || esc <= 0) continue;
            double t = 250 / lee + 90 / esc;                                  // lo que pesa un pedido común
            if (t < mejorT) {
                mejorT = t;
                mejor = new double[]{n[k], lee, esc};
            }
        }
        return mejor;
    }
}
