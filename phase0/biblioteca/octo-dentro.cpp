/* octo-dentro: busca ADENTRO de los artículos con el índice de palabras (Xapian) que Kiwix ya guarda en muchos archivos ZIM. No arma nada ni gasta lugar: lo lee desde donde está.
 *   octo-dentro ARCHIVO DESDE CUANTOS IDIOMA PREGUNTA      DESDE = en qué byte empieza el índice (lo dice octo-zim indice-adentro). Un renglón por artículo: puntaje<TAB>ruta
 * Se compila en el Alpine de compilar (tools/); usa libxapian.so, que va al lado. Autor: Nicolás Bergese. */
#include <xapian.h>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>
int main(int c, char **v) {
    if (c != 6) { fprintf(stderr, "octo-dentro ARCHIVO DESDE CUANTOS IDIOMA PREGUNTA\n"); return 2; }
    try {
        int d = open(v[1], O_RDONLY | O_CLOEXEC); if (d < 0 || lseek(d, atoll(v[2]), SEEK_SET) < 0) return 1;
        Xapian::Database b(d); Xapian::QueryParser q; q.set_database(b); q.set_default_op(Xapian::Query::OP_OR);
        std::string sw = b.get_metadata("stopwords"), l = b.get_metadata("language"); Xapian::SimpleStopper s; for (size_t i = 0; i < sw.size();) { size_t j = sw.find('\n', i); if (j == std::string::npos) j = sw.size(); s.add(sw.substr(i, j - i)); i = j + 1; } q.set_stopper(&s);
        const char *raiz = "spanish"; if (l.compare(0, 2, "en") == 0 || v[4][0] == 'e' && v[4][1] == 'n') raiz = "english"; q.set_stemmer(Xapian::Stem(raiz)); q.set_stemming_strategy(Xapian::QueryParser::STEM_ALL);
        Xapian::Enquire e(b); e.set_query(q.parse_query(v[5], Xapian::QueryParser::FLAG_CJK_NGRAM)); Xapian::MSet m = e.get_mset(0, (unsigned)atoi(v[3]));
        for (auto i = m.begin(); i != m.end(); ++i) printf("%d\t%s\n", i.get_percent(), i.get_document().get_data().c_str());
        return 0;
    } catch (const Xapian::Error &e) { fprintf(stderr, "octo-dentro: %s\n", e.get_msg().c_str()); return 1; }
}
