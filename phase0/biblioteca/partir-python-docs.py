#!/usr/bin/env python3
"""La documentación de Python (HTML de Sphinx) → una biblioteca ZIM con un artículo por función, clase, método o sección. Uso: partir-python-docs.py CARPETA_HTML SALIDA.zim"""
import glob, html, os, re, sys
import lxml.html
from libzim.writer import Compression, Creator, Hint, Item, StringProvider
D, SAL = sys.argv[1], sys.argv[2]; ART = {}
def limpio(t): return re.sub(r"\s+", " ", t).strip()
def bloques(e, o):                                                       # solo párrafos, renglones de lista, tablas como texto y código
    for h in e:
        if not isinstance(h.tag, str): continue
        c = h.get("class") or ""
        if h.tag == "pre": o.append("<pre>" + html.escape(h.text_content().rstrip("\n")) + "</pre>")
        elif h.tag == "p" or (h.tag == "dt" and not h.xpath(".//p")): t = limpio(h.text_content()); t and o.append("<p>" + html.escape(t) + "</p>")
        elif h.tag == "li" and not h.xpath("./p|./ul|./ol|./dl|.//pre"): t = limpio(h.text_content()); t and o.append("<li>" + html.escape(t) + "</li>")
        elif h.tag == "tr": t = " | ".join(limpio(x.text_content()) for x in h); t and o.append("<li>" + html.escape(t) + "</li>")
        elif h.tag in ("script", "style", "nav") or "toctree" in c: continue
        else: bloques(h, o)
def sumar(ruta, tit, cuerpo):
    n = sum(len(re.sub("<[^>]+>", "", x)) for x in cuerpo)
    if n < 40: return
    r, k = ruta, 2
    while r in ART: r = f"{ruta}-{k}"; k += 1
    ART[r] = (tit[:160], f"<html><body><h1>{html.escape(tit)}</h1>" + "".join(cuerpo) + "</body></html>")
for f in sorted(glob.glob(D + "/library/**/*.html", recursive=True) + glob.glob(D + "/tutorial/*.html") + glob.glob(D + "/howto/*.html") + glob.glob(D + "/faq/*.html") + glob.glob(D + "/reference/*.html") + [D + "/glossary.html", D + "/license.html"]):
    b = lxml.html.parse(f).getroot().xpath("//div[@role='main']"); p = os.path.relpath(f, D)[:-5]
    if not b: continue
    b = b[0]
    for x in b.xpath(".//a[contains(@class,'headerlink')]"): x.drop_tree()
    h1 = b.xpath(".//h1"); pag = limpio(h1[0].text_content()) if h1 else p
    for dt in reversed(b.xpath(".//dl/dt[contains(@class,'sig') and @id]")):        # de adentro hacia afuera: el método antes que su clase
        dl, i = dt.getparent(), dt.get("id"); firma = limpio(dt.text_content()); dd = dt.getnext()
        while dd is not None and dd.tag == "dt": dd = dd.getnext()
        o = ["<pre>" + html.escape(firma) + "</pre>"]; dd is not None and bloques(dd, o); sumar(f"{p}/{i}", i if "." in i or p.startswith("library") else f"{i} ({pag})", o + [f"<p>De: {html.escape(pag)}</p>"])
        m = dl.xpath("./dt")
        if dt is m[0] and dl.getparent() is not None: dl.drop_tree()
    for s in reversed(b.xpath(".//section[@id]")):
        h = s.xpath("./h1|./h2|./h3|./h4|./h5"); t = limpio(h[0].text_content()) if h else s.get("id")
        for x in h: x.drop_tree()
        o = []; bloques(s, o); sumar(f"{p}/{s.get('id')}", t if t == pag else f"{t} — {pag}", o); s.getparent() is not None and s.drop_tree()
class P(Item):
    def __init__(s, u): super().__init__(); s.u = u
    def get_path(s): return s.u
    def get_title(s): return ART[s.u][0]
    def get_mimetype(s): return "text/html"
    def get_contentprovider(s): return StringProvider(ART[s.u][1])
    def get_hints(s): return {Hint.FRONT_ARTICLE: True}
if os.path.exists(SAL): os.unlink(SAL)
with Creator(SAL).config_compression(Compression.zstd) as c:
    c.set_mainpath("tutorial/index/tutorial-index" if "tutorial/index/tutorial-index" in ART else next(iter(ART)))
    for k, v in {"Title": "Python 3.12 en castellano", "Language": "spa", "Date": __import__("datetime").date.today().isoformat(), "Name": "python-es", "Creator": "Python Software Foundation y traductores de python-docs-es", "Description": "Documentación de Python, un artículo por función o sección"}.items(): c.add_metadata(k, v)
    for u in ART: c.add_item(P(u))
print(f"{len(ART)} artículos, {os.path.getsize(SAL) / 1e6:.1f} MB")
