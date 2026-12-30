import numpy as np, wave
T,MA,da,db=eval(open("marcas").read()); S=44100; n=int(T*S); t=np.arange(n)/S; o=np.zeros((n,2))
hz=lambda m:440*2**((m-69)/12); AC=[(38,57,62,65,69),(34,53,58,62,65),(41,57,60,65,69),(36,55,60,64,67)]; D=7.6
for i in range(int(T/D)+1):
    a=max(0,i*D-1.2); b=min(T,(i+1)*D+1.6); k=slice(int(a*S),int(b*S)); x=t[k]-a; L=b-a; e=np.clip(x/2.2,0,1)*np.clip((L-x)/2.4,0,1); e=e*e*(3-2*e)
    for j,m in enumerate(AC[i%4]):
        for c in(0,1):
            f=hz(m)*(1+(c-.5)*.0016); o[k,c]+=e*(.10 if j==0 else .045)*(np.sin(2*np.pi*f*x+j)+.22*np.sin(4*np.pi*f*x)+.07*np.sin(6*np.pi*f*x))*(1+.12*np.sin(x*.9+j))
def campana(a,m,g=.10,pan=.5):
    k=slice(int(a*S),min(n,int((a+2.6)*S))); x=t[k]-a; w=np.exp(-x*2.6)*np.clip(x/.006,0,1)*(np.sin(2*np.pi*hz(m)*x)+.35*np.sin(2*np.pi*hz(m)*2.76*x)*np.exp(-x*6)); o[k,0]+=g*w*(1-pan); o[k,1]+=g*w*pan
campana(MA[0]+.8,81); campana(MA[5]+4.6,86,.11,.3); campana(MA[5]+4.8,89,.08,.4); campana(MA[6]+4.2,86,.11,.7); campana(MA[6]+4.4,93,.08,.6)
for i in range(30): campana(MA[7]+.5+.17*(i+1),[74,77,81,84,86][i%5],.03,.25+.5*(i%2))
campana(MA[8]+.9,69,.1); campana(MA[15]+.6,81); campana(MA[15]+1.8,86,.08)
campana(MA[2]+3.6,81,.07); campana(MA[2]+11.8,86,.08); campana(MA[3]+5.4,77,.06); campana(MA[3]+12.2,84,.06); [campana(MA[11]+.3+2.3*i,[74,77,81,84][i],.06) for i in range(4)]; campana(MA[14]+4.8,86,.08)
f=np.clip(t/1,0,1)*np.clip((T-t)/2.5,0,1); o*=f[:,None]; o=np.tanh(o*1.6); o*=.5/np.abs(o).max()
w=wave.open("s.wav","wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(S); w.writeframes((o*32767).astype("<i2").tobytes())
