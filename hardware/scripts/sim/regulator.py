"""TPS54302 on the Mini and Midi, using TI's own PSpice transient model in ngspice.
The model is TI's copyright and is not in this repo: download SLVMBL9 from the TPS54302 product page.
Usage: regulator.py MODEL.LIB CASE OUTDIR    CASE is board-test-caps[-host uF], such as mini3v3-step-low or midi5v-start-typ-400.
  board: mini3v3 midi5v midi3v3   test: step burst loop start   caps: typ low (after DC bias and tolerance)
CFF and RT in the environment override the feedforward capacitor and the solver tolerance."""
import subprocess,sys,os
LIB,case,out=sys.argv[1:4]
# vin, rtop, rbot, cff, L, DCR, Cout each side of the switch, load low/high, host cap
B={'mini3v3':(5,'100k','21.5k','22p','6.8u','37m',(.2,2)),'midi5v':(12,'100k','13.3k','33p','10u','50m',(.1,1)),'midi3v3':(12,'100k','22.1k','22p','6.8u','37m',(.1,1))}
CO={'typ':{'mini3v3':34e-6,'midi3v3':34e-6,'midi5v':26e-6},'low':{'mini3v3':18e-6,'midi3v3':18e-6,'midi5v':14e-6}}
b,mode,caps,host=(case.split('-')+['0'])[:4]
vin,rt,rb,cf,L,dcr,(lo,hi)=B[b]; co=CO[caps][b]; cf=os.environ.get('CFF',cf); rsw='30m'; host=float(host)*1e-6
rbv=float(rb[:-1]); vo=.6*(1+100/rbv)
tones=(10e3,20e3,35e3,50e3,70e3,100e3)
if mode=='step': ss,T,src=1,960e-6,f'Il o2 0 PWL(0 {hi} 200u {hi} 210u {lo} 500u {lo} {500+hi-lo}u {hi} 720u {hi} {720+hi-lo}u {lo})'
elif mode=='loop': ss,T,src=1,650e-6,f'Rlo o2 0 {vo/hi}'
elif mode=='burst': ss,T,src=1,960e-6,f'Il o2 0 PWL(0 {hi/2} 200u {hi/2} 210u .1 500u .1 500.5u .6 720u .6 720.5u .1)'
else: ss,T,src=0,7e-3,f'Rlo o2 0 {vo/hi}'
nodes=['out']+[f'j{k}' for k in range(1,len(tones))]+['top']
inj='Vj out top 0' if mode!='loop' else '\n'.join(f'Vj{k} {nodes[k]} {nodes[k+1]} SIN(0 2.5m {f} 0)' for k,f in enumerate(tones))
v0=vo if ss else 0
n=f'''{case}
.include {LIB}
Vin vs 0 PWL(0 0 20u {vin})
Rs vs vin 50m
Ci vin 0 10u IC=0
Xu boot en 0 ph vin fb TPS54302_TRANS PARAMS: STEADY_STATE={ss}
Cb boot ph 100n IC=0
Csw ph sn 150p
Rsn sn 0 3
L1 ph l {L} IC=0
Rl l out {dcr}
Co out x {co} IC={v0}
Rx x 0 3m
C1 out 0 1u IC={v0}
{inj}
Rt top fb {rt}
Rb fb 0 {rb}
Cff top fb {cf} IC={v0-.6 if ss else 0}
Rf out o2 {rsw}
C2 o2 0 1u IC={v0}
{f"Ch o2 hy {host} IC={v0}{chr(10)}Rh hy 0 10m" if host else ""}
{src}
.options method=gear maxord=2 reltol={os.environ.get('RT','1e-2')} abstol=1e-4 vntol=1e-3 chgtol=1e-12 itl4=300 cshunt=1e-12
.tran 50n {T} 0 uic
.control
run
linearize v(out) v(top) v(o2) i(L1) v(vin)
set wr_singlescale
wrdata {out}/{case}.txt v(out) v(top) v(o2) i(L1) v(vin)
.endc
.end
'''
d=f'{out}/{case}.d'; os.makedirs(d,exist_ok=True); open(d+'/.spiceinit','w').write('set ngbehavior=psa\n'); open(d+'/r.cir','w').write(n)
r=subprocess.run(['ngspice','-b','r.cir'],cwd=d,capture_output=True,text=True); open(d+'/log','w').write(r.stdout+r.stderr)
print(case,'ok' if os.path.exists(f'{out}/{case}.txt') else r.stderr[-400:])
