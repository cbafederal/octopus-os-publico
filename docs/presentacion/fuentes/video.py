import cv2, numpy as np, subprocess, sys, re, math, os
from PIL import Image, ImageDraw, ImageFont
C=os.path.abspath(os.path.dirname(__file__)+"/../../..")+"/"; R=C+"phase0/tests/autorreparar/resultados/"; W,H,F=1920,1080,30
FT="/usr/share/fonts/opentype/inter/"; f=lambda n,s:ImageFont.truetype(FT+n+".otf",s)
MONO=[p for p in subprocess.run(["fc-match","-f","%{file}","monospace"],capture_output=True,text=True).stdout.split("\n")][0]
su=lambda t:(lambda t:t*t*(3-2*t))(min(1,max(0,t)))
lam=Image.open(C+"phase0/alpine/escritorio/arte/octo-laminas.png").convert("RGB")
def lamina(c,r,w): h=int(w*335/378); return lam.crop((c*384+3,int(r*1024/3)+3,c*384+381,int((r+1)*1024/3)-3)).resize((w,h),Image.LANCZOS)
yy,xx=np.mgrid[0:H,0:W].astype(np.float32); d=np.clip(1-np.hypot((xx-W*.5)/1250,(yy-H*.42)/760),0,1)[...,None]
rng=np.random.default_rng(1); FONDO=Image.fromarray(np.clip(np.array([8,14,34])+d*np.array([14,38,92])+rng.normal(0,.9,(H,W,1)),0,255).astype(np.uint8))
def masc(w,h,r): m=Image.new("L",(w*2,h*2),0); ImageDraw.Draw(m).rounded_rectangle((0,0,w*2-1,h*2-1),r*2,fill=255); return m.resize((w,h),Image.LANCZOS)
def suave(im,b=90): # la lámina entra con los bordes fundidos en el agua
    w,h=im.size; a=np.minimum(np.minimum(np.arange(w)[None],np.arange(w)[::-1][None]),np.minimum(np.arange(h)[:,None],np.arange(h)[::-1][:,None]))/b; a=np.clip(a,0,1); return Image.fromarray((a*a*(3-2*a)*255).astype(np.uint8))
def txt(im,x,y,s,fo,col=(255,255,255),op=1,anc="mm"):
    if op<=0: return im
    if op<1: c=Image.new("RGBA",im.size,(0,0,0,0)); ImageDraw.Draw(c).text((x,y),s,font=fo,fill=col+(int(255*op),),anchor=anc); im.paste(c,(0,0),c); return im
    ImageDraw.Draw(im).text((x,y),s,font=fo,fill=col,anchor=anc); return im
GR=(168,194,235); CE=(120,214,255); SW,SH=1376,860; SX,SY=(W-SW)//2,54; M=masc(SW,SH,22)
def pantalla(a): im=FONDO.copy(); im.paste(Image.fromarray(cv2.cvtColor(cv2.resize(a,(SW,SH),interpolation=cv2.INTER_LANCZOS4),cv2.COLOR_BGR2RGB)),(SX,SY),M); ImageDraw.Draw(im).rounded_rectangle((SX,SY,SX+SW-1,SY+SH-1),22,outline=(60,96,160),width=2); return im
def leer(p): return cv2.imread(p)
# cuadros reales de la luz, con su tiempo
v=cv2.VideoCapture(R+"luces/luces-reales.mp4"); q=[]
while True:
    k,a=v.read()
    if not k: break
    q.append(a)
corte=6.75; fps=24
def tramo(t0,t1):
    fr=q[int(t0*fps):int(t1*fps)]; o=[(0,fr[0])]
    for i in range(1,len(fr)):
        if np.abs(fr[i][::4,::4].astype(int)-o[-1][1][::4,::4]).max()>14: o.append((i/fps,fr[i]))
    return o,len(fr)/fps
def en(o,t):
    for i in range(len(o)-1):
        if t<o[i+1][0]: u=(t-o[i][0])/(o[i+1][0]-o[i][0]); return cv2.addWeighted(o[i][1],1-u,o[i+1][1],u,0)
    return o[-1][1]
A,da=tramo(0,corte-.05); B,db=tramo(corte+.1,len(q)/fps)
def pie(im,t,s1,s2,op=1): txt(im,W/2,SY+SH+58,s1,f("InterDisplay-SemiBold",46),op=op); txt(im,W/2,SY+SH+112,s2,f("Inter-Regular",30),GR,op); return im
RO=[]
for l in open(R+"final/vivo.log",errors="replace"):
    m=re.match(r"RES (\d+) \w SI (\d+) (.*)",l.strip())
    if m and m[1]!="0": RO.append((m[3],int(m[2])))
RO.append(("No arranca: se dañó el programa que prende todo",None)); assert len(RO)==30,len(RO)
P1,PL,PT=lamina(0,0,760),lamina(2,0,820),lamina(3,2,760)
def e1(t,T):
    im=FONDO.copy(); a=su((t-.2)/1.2); p=P1; m=suave(p).point(lambda x:int(x*a)); im.paste(p,(150,int(205+24*(1-a))),m)
    txt(im,960,430,"OCTOPUS OS",f("InterDisplay-Bold",118),op=su((t-.7)/.8),anc="lm"); txt(im,964,545,"Un sistema operativo",f("Inter-Regular",44),GR,su((t-1.4)/.7),"lm"); txt(im,964,603,"donde la IA es el sistema",f("Inter-Regular",44),GR,su((t-1.4)/.7),"lm"); return im
K=C+"docs/presentacion/fuentes/capturas/"
def cap(n,c=None):
    a=leer(K+n+".png")
    if a.shape[0]*1.6>a.shape[1]+2 or a.shape[1]/a.shape[0]>1.62: z=np.zeros((800,1280,3),np.uint8); h=int(1280*a.shape[0]/a.shape[1]); r=cv2.resize(a,(1280,h),interpolation=cv2.INTER_LANCZOS4); z[(800-h)//2:(800-h)//2+h]=r; a=z
    return a if c is None else a[c[1]:c[1]+550,c[0]:c[0]+880]
def tomas(L):  # L: (cuándo entra, cuadro, título, detalle)
    P=[(t0,pantalla(a),s1,s2) for t0,a,s1,s2 in L]
    def e(t,T):
        i=max(k for k,p in enumerate(P) if t>=p[0]); im=P[i][1].copy(); u=su((t-P[i][0])/.45)
        if i and u<1: im=Image.blend(P[i-1][1],im,u)
        return pie(im,t,P[i][2],P[i][3],1 if i and P[i-1][2]==P[i][2] else u)
    return e
x1=tomas([(0,cap("escritorio"),"La IA ya viene adentro","Escritorio real, en una máquina virtual")])
x2=tomas([(0,cap("iva0",(200,200)),"Pedile un programa","Con dos ejemplos de lo que querés"),(3.4,cap("iva1",(200,95)),"Lo escribe y lo prueba","Antes de guardarlo pide permiso. Espera recortada."),(9.4,cap("b1",(200,20)),"Queda con su propia ventana","1500 más IVA"),(11.6,cap("b2",(200,20)),"Queda con su propia ventana","1500 más IVA: 1.815")])
x3=tomas([(0,cap("memoria1",(200,95)),"Hace cuentas y mira tu PC","En criollo, sin comandos"),(5.2,cap("wiki1",(200,185)),"Consulta Wikipedia sin conexión","Viene guardada adentro y dice de dónde lo sacó"),(12,cap("brazos"),"Suma brazos con más conocimiento","Se descargan una vez y quedan para usar sin internet")])
PG=lamina(3,1,700)
def y1(t,T):
    im=FONDO.copy(); a=su(t/.8); im.paste(PG,(170,int(230+18*(1-a))),suave(PG).point(lambda x:int(x*a))); o=su((t-.4)/.6); txt(im,980,470,"Cómo instalarlo",f("InterDisplay-Bold",92),op=o,anc="lm"); txt(im,984,575,"En un pendrive, sin tocar el disco de tu PC",f("Inter-Regular",40),GR,su((t-1)/.6),"lm"); return im
PA=[("1","Descargá la ISO","Unos 2 GB. La IA viene adentro."),("2","Grabala en un pendrive de 8 GB o más","Con Rufus en modo DD, o con balenaEtcher. Se borra lo que tenga."),("3","Apagá la PC y prendela con el pendrive puesto","Apretá F12, F11, F10, F9, F7 o Esc, según la marca."),("4","Elegí el pendrive","Pide una PC de 64 bits con 4 GB de memoria.")]
def y2(t,T):
    im=FONDO.copy()
    for i,(n,a,b) in enumerate(PA):
        o=su((t-.2-i*2.3)/.5); y=170+i*215; txt(im,250,y+34,n,f("InterDisplay-Bold",120),CE,o); txt(im,370,y,a,f("InterDisplay-SemiBold",54),op=o,anc="lm"); txt(im,372,y+70,b,f("Inter-Regular",38),GR,o,"lm")
    return im
y3=tomas([(0,cap("g0"),"Aparece este menú","Dejá «Arrancar OCTOPUS OS» y esperá")])
SB=["Enroll key from disk","OCTO_EFI","OCTOPUS.cer","Continue","Yes","Reboot"]
def y4(t,T):
    im=FONDO.copy(); txt(im,W/2,170,"¿Sale una pantalla azul?",f("InterDisplay-SemiBold",66),op=su(t/.5)); txt(im,W/2,255,"Es Secure Boot. Elegí esto, una sola vez por PC:",f("Inter-Regular",40),GR,su((t-.4)/.5))
    for i,p in enumerate(SB): o=su((t-1-i*.5)/.4); txt(im,640,380+i*92,str(i+1),f("InterDisplay-Bold",50),CE,o); txt(im,710,380+i*92,p,ImageFont.truetype(MONO,46),op=o,anc="lm")
    return im
y5=tomas([(0,cap("guardar",(205,110)),"Tocá «Sin guardar» en la barra","Usa el lugar libre del pendrive"),(4.6,cap("guardado",(205,110)),"Y todo lo que hagas queda","Programas, Wi-Fi, notas y configuración")])
def y0(t,T): return pie(pantalla(en(A,0)),t,"Y cuando algo se rompe, se arregla solo","",su(t/.5))
def e3(t,T): x=t-1.9; return pie(pantalla(en(A,max(0,min(x,da)))),t,"Dañamos el programa de la IA" if t<4.6 else "Lo encontró y lo repuso","Nadie tocó nada más" if t<4.6 else "La luz va de OCTOPUS a la pieza rota",su(t/.4) if t<4.6 else su((t-4.6)/.4))
def e4(t,T): x=t-1.6; return pie(pantalla(en(B,max(0,min(x,db)))),t,"Cortamos la conexión a la red" if t<4.2 else "La volvió a levantar","Sin internet y sin preguntar" if t<4.2 else "En la barra queda el aviso: «Me reparé»",su(t/.4) if t<4.2 else su((t-4.2)/.4))
def e5(t,T):
    im=FONDO.copy(); n=int(min(30,max(0,(t-.5)/.17))); txt(im,130,96,"Lo rompimos de 30 maneras",f("InterDisplay-SemiBold",58),anc="lm"); fo,fs=f("Inter-Regular",25),f("Inter-SemiBold",25); dr=ImageDraw.Draw(im)
    for i in range(n):
        s,g=RO[i]; s=re.sub(r" \((libgtk|/dev/\w+|lo|DNS|la ruta|las ventanas|corte de luz)\)","",s); x=130+(i%2)*850; y=190+(i//2)*47; dr.line([(x,y+1),(x+7,y+8),(x+20,y-8)],fill=(111,211,168),width=4,joint="curve"); dr.text((x+38,y),s,font=fo,fill=(226,236,252),anchor="lm"); dr.text((x+800,y),f"{g} s" if g else "al prender",font=fs,fill=CE,anchor="rm")
    txt(im,130,970,"30 de 30 arregladas sin que nadie lo tocara",f("InterDisplay-SemiBold",46),op=su((t-6)/.5),anc="lm"); return im
def e6(t,T):
    im=FONDO.copy(); txt(im,W/2,300,"Y con roturas que no conocía…",f("InterDisplay-SemiBold",60),op=su(t/.5)); txt(im,W/2,500,"3 de 15",f("InterDisplay-Bold",190),CE,su((t-.9)/.6)); txt(im,W/2,700,"Todavía falla casi siempre.",f("Inter-Regular",42),GR,su((t-1.8)/.5)); txt(im,W/2,762,"Ese es el número que queremos subir.",f("Inter-Regular",42),GR,su((t-1.8)/.5)); return im
TE=[("$ octo-solucion probar",0),("cambia   /etc/prueba.conf",1),("-letra=chica",2),("+letra=grande",3),("",0),("$ octo-solucion aplicar",0),("Listo: 1 archivo quedó como en la prueba.",1),("",0),("$ octo-solucion deshacer",0),("Volví todo a como estaba antes.",1)]
def e7(t,T):
    im=FONDO.copy(); txt(im,W/2,120,"Prueba el arreglo en una copia antes de tocar nada",f("InterDisplay-SemiBold",56),op=su(t/.5)); dr=ImageDraw.Draw(im); dr.rounded_rectangle((330,215,1590,875),24,fill=(9,16,34),outline=(60,96,160),width=2); fo=ImageFont.truetype(MONO,33)
    for i,(s,c) in enumerate(TE[:int(max(0,(t-.6)/.42))]): dr.text((390,275+i*58),s,font=fo,fill=[CE,(220,230,248),(255,140,140),(130,226,170)][c],anchor="lm")
    txt(im,W/2,955,"Si no te gusta, se deshace",f("Inter-Regular",38),GR,su((t-4.6)/.5)); return im
def e8(t,T):
    im=FONDO.copy(); a=su(t/.9); im.paste(PT,(150,int(205+18*(1-a))),suave(PT).point(lambda x:int(x*a))); o=su((t-.6)/.6)
    txt(im,960,350,"Enseñale una reparación",f("InterDisplay-Bold",70),op=o,anc="lm"); txt(im,964,440,"OCTOPUS OS está en desarrollo.",f("Inter-Regular",38),GR,su((t-1.1)/.6),"lm"); txt(im,964,492,"Contanos qué se rompe en tu PC",f("Inter-Regular",38),GR,su((t-1.1)/.6),"lm"); txt(im,964,544,"o mandá tu aporte.",f("Inter-Regular",38),GR,su((t-1.1)/.6),"lm")
    txt(im,964,660,"GitHub: cbafederal",f("Inter-SemiBold",38),CE,su((t-1.8)/.6),"lm"); txt(im,964,740,"Creado por Nicolás Bergese · Córdoba, Argentina",f("Inter-Regular",30),GR,su((t-2.2)/.6),"lm"); return im
E=[(e1,5.2),(x1,4.6),(x2,15.4),(x3,17),(y0,3.2),(e3,1.9+da+1.2),(e4,1.6+db+1.6),(e5,9.8),(e6,6.6),(e7,8.2),(y1,4.2),(y2,11.5),(y3,5),(y4,8),(y5,9),(e8,7.6)]
if len(sys.argv)>1:
    h=[]; T=0
    for i,(g,D) in enumerate(E): h.append(g(D-1.2 if i not in(5,6) else 4.8,D).resize((800,450))); T+=D
    print("dura",round(T,1),"mono",MONO); s=Image.new("RGB",(1600,3600)); [s.paste(x,((i%2)*800,(i//2)*450)) for i,x in enumerate(h)]; s.save("/tmp/vid/hoja.png"); sys.exit()
p=subprocess.Popen(["ffmpeg","-y","-loglevel","error","-f","rawvideo","-pix_fmt","rgb24","-s",f"{W}x{H}","-r",str(F),"-i","-","-c:v","libx264","-crf","20","-preset","veryfast","-pix_fmt","yuv420p","/tmp/vid/mudo.t.mp4"],stdin=subprocess.PIPE); fin=None; T=0; MA=[]
for g,D in E:
    n=int(D*F); MA.append(T)
    for k in range(n):
        im=np.asarray(g(k/F,D))
        if fin is not None and k<12: u=su((k+1)/13); im=cv2.addWeighted(fin,1-u,im,u,0)
        p.stdin.write(im.tobytes())
    fin=im.copy(); T+=n/F
p.stdin.close(); assert p.wait()==0; os.rename("/tmp/vid/mudo.t.mp4","/tmp/vid/mudo.mp4"); open("/tmp/vid/marcas","w").write(repr((T,MA,da,db)))
