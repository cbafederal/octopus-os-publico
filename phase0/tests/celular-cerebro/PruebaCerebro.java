package ar.octopus.celular;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.file.Files;
import java.util.Arrays;

/** El Cerebro.java del APK, corriendo en la PC: bajada con cortes de verdad y el motor de verdad. Lo larga run.sh. */
public class PruebaCerebro {
    static int mal;

    static void ok(String t, boolean c, Object d) {
        if (!c) mal++;
        System.out.println((c ? "OK   " : "MAL  ") + t + (c ? "" : "\n     " + d));
    }

    public static void main(String[] a) throws Exception {
        File casa = Files.createTempDirectory("cer").toFile();
        final long[] v = new long[3];
        final String[] ult = {""};
        Cerebro.Oyente o = new Cerebro.Oyente() {
            public void avance(String q, long van, long t) {
                if (q.equals("esperando")) v[0]++;
                if (q.equals("bajando")) v[1]++;
                v[2] = Math.max(v[2], t);
            }

            public void parcial(String t) {
                ult[0] = t;
            }
        };
        String lista = new String(Files.readAllBytes(new File(a[0]).toPath()), "UTF-8");
        java.util.List<Cerebro.Modelo> l = Cerebro.lista(lista);
        ok("lee cerebros.txt y deja afuera el de 7.000 millones", l.size() == 3 && l.get(1).id.equals("chico") && l.get(1).sha.length() == 64, l.size());
        ok("elige según la RAM", Cerebro.recomendado(7500).equals("chico") && Cerebro.recomendado(2800).equals("mini") && Cerebro.recomendado(11500).equals("mediano") && Cerebro.recomendado(1200).isEmpty()
                && Cerebro.entra(l.get(2), 7500) && !Cerebro.entra(l.get(2), 3700) && !Cerebro.entra(l.get(1), 2800), "");
        Cerebro.ESPERAS[0] = Cerebro.ESPERAS[1] = 1;
        Cerebro c = new Cerebro(casa, new File(a[1]));
        String url = a[3], sha = a[4];
        File f = new File(casa, "x.gguf");
        ok("baja con cortes, sigue desde donde quedó y la huella da", c.bajar(url + "/corta", sha, f, o).isEmpty() && v[0] >= 2 && v[1] > 0 && Cerebro.huella(f).equals(sha), v[0] + " " + v[1]);
        f.delete();
        FileOutputStream p = new FileOutputStream(new File(casa, "x.gguf.parte"));
        byte[] todo = Files.readAllBytes(new File(a[5]).toPath());
        p.write(todo, 0, todo.length / 2);
        p.close();
        ok("con la app cerrada a mitad de camino, sigue y no empieza de nuevo", c.bajar(url + "/sigue", sha, f, o).isEmpty(), "");
        f.delete();
        ok("un sitio que no sabe seguir: empieza de cero y queda bien", bajarA(c, url + "/sinrango", sha, f, o, todo).isEmpty() && Cerebro.huella(f).equals(sha), "");
        f.delete();
        ok("archivo cambiado: no lo usa", c.bajar(url + "/trucho", sha, f, o).contains("huella") && !f.exists() && !new File(casa, "x.gguf.parte").exists(), "");
        ok("si la página no lo entrega, lo dice", c.bajar(url + "/nada", sha, f, o).contains("404"), "");
        ok("lee lo que manda el motor con acentos y comillas", Cerebro.contenido("{\"choices\":[{\"delta\":{\"content\":\"\\u00a1Hola \\\"che\\\"\\n\"}}]}").equals("¡Hola \"che\"\n"), "");
        File lib = new File(casa, "enciclopedia");
        lib.mkdirs();
        new File(lib, "wikipedia_es_top_mini_2026-07.zim").createNewFile();
        ok("biblioteca: baja la edición más nueva, con cortes, y saca la vieja", c.bajarBiblioteca(url + "/zim/", "wikipedia_es_top_mini", lib, o).isEmpty() && Arrays.equals(lib.list(), new String[]{"wikipedia_es_top_mini_2026-10.zim"}), Arrays.toString(lib.list()));
        String z = Cerebro.biblioteca(new File(a[6]), "buscar", "1", "300", "¿Quién fue José de San Martín?", a[7]);
        ok("biblioteca: busca con acentos y signos", z.contains("Yapeyú") && Cerebro.biblioteca(new File("/no"), "x").isEmpty(), z);
        if (a[1].equals("-")) System.exit(mal == 0 ? 0 : 1);
        Cerebro.Modelo m = l.get(1);
        Files.createSymbolicLink(new File(casa, m.archivo).toPath(), new File(a[2]).toPath());
        long t0 = System.currentTimeMillis();
        String e = c.prender(m, 2);
        ok("el motor de verdad carga el modelo definitivo", e.isEmpty(), e + new String(Files.readAllBytes(new File(casa, "motor.log").toPath())));
        System.out.println("     cargó en " + (System.currentTimeMillis() - t0) + " ms");
        String[] r = c.pensar("{\"stream\":true,\"temperature\":0,\"max_tokens\":40,\"messages\":[{\"role\":\"user\",\"content\":\"¿Cuál es la capital de Francia? Contestá en una oración.\"}]}", o);
        ok("contesta, y se ve mientras escribe", r[0].equals("200") && r[1].contains("París") && !ult[0].isEmpty() && Cerebro.numero(r[2], "predicted_per_second") > 0, Arrays.toString(r));
        System.out.println("     «" + r[1] + "»");
        int puerto = puerto(c);
        java.net.HttpURLConnection h = (java.net.HttpURLConnection) new java.net.URL("http://127.0.0.1:" + puerto + "/v1/chat/completions").openConnection(java.net.Proxy.NO_PROXY);
        h.setDoOutput(true);
        h.getOutputStream().write("{\"messages\":[]}".getBytes());
        ok("otra app no lo puede usar sin la contraseña", h.getResponseCode() == 401, h.getResponseCode());
        final Cerebro cc = c;
        new Thread() {
            public void run() {
                Cerebro.dormir(2500);
                cc.frenarPensar();
            }
        }.start();
        r = c.pensar("{\"stream\":true,\"max_tokens\":900,\"messages\":[{\"role\":\"user\",\"content\":\"Contame un cuento larguísimo.\"}]}", o);
        ok("se puede frenar", r[0].equals("0") && r[1].equals("frenado"), Arrays.toString(r));
        r = c.pensar("{\"stream\":true,\"max_tokens\":8,\"messages\":[{\"role\":\"user\",\"content\":\"Hola\"}]}", o);
        ok("y después sigue andando", r[0].equals("200"), Arrays.toString(r));
        double[] d = c.medir(m, o);
        ok("mide la velocidad", d != null && d[1] > 0 && d[2] > 0, Arrays.toString(d));
        System.out.println("     núcleos, lee y escribe por segundo: " + Arrays.toString(d));
        c.apagar();
        ok("apagado, no queda nada corriendo", !c.prendido() && c.pensar("{}", o)[0].equals("0"), "");
        c.borrar(m);
        ok("borrar", !c.esta(m), "");
        System.out.println(mal == 0 ? "TODO OK" : mal + " MAL");
        System.exit(mal == 0 ? 0 : 1);
    }

    static String bajarA(Cerebro c, String u, String s, File f, Cerebro.Oyente o, byte[] t) throws Exception {
        FileOutputStream p = new FileOutputStream(f.getPath() + ".parte");
        p.write(t, 0, 5000);
        p.close();
        return c.bajar(u, s, f, o);
    }

    static int puerto(Cerebro c) throws Exception {
        java.lang.reflect.Field f = Cerebro.class.getDeclaredField("puerto");
        f.setAccessible(true);
        return f.getInt(c);
    }
}
