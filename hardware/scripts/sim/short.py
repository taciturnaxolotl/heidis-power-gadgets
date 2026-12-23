"""Hard short on an eFuse output: backward-Euler nodal solver (fixed 1 ns step), piecewise-linear diode.
Node voltages: 0 a, 1 in, 2 xi (input cap), 3 out, 4 xo (output cap), 5 da (diode), 6 l (lead end)."""
import numpy as np
def sim(V=12,lim=2.5,cin=12e-6,cout=1.5e-6,dio=(.32,.03,.6e-9),lead=100e-9,rs=.02,esr=.005,trip=.5e-6,lsrc=1e-6,rsrc=.08,ron=.0283,i0=0.,T=30e-6,h=1e-9,t0=1e-6,toff=60e-9,rsnub=None):
    N=7; Cs=[(1,2,cin,V),(3,4,cout,V)]   # caps: value sits between node and its ESR/ESL branch
    L=[('src',0,1,lsrc),('ci',2,-1,.5e-9),('co',4,-1,.5e-9),('lead',3,6,lead)]
    if dio: L.append(('d',-1,5,dio[2]))
    v=np.full(N,V,float); v[2]=v[4]=v[5]=0; v[6]=V; vc=[V,V]; iL={k[0]:0. for k in L}; iL['src']=iL['lead']=i0
    q=0.; trip_t=None; on=False; out=[]; cp=30e-12
    for k in range(int(T/h)):
        t=k*h
        if trip_t is None: ge=1/ron
        else: ge=max(1e-6,1/ron*np.exp(-(t-trip_t)/(toff/6)))
        gs=1/rs if t>t0 else (i0/V if i0 else 1e-6)
        for _ in range(4):
            A=np.zeros((N,N)); b=np.zeros(N)
            def g(a,c,x):
                if a>=0: A[a,a]+=x
                if c>=0: A[c,c]+=x
                if a>=0 and c>=0: A[a,c]-=x; A[c,a]-=x
            def inj(a,x):
                if a>=0: b[a]+=x
            for n in range(N): g(n,-1,cp/h); inj(n,cp/h*v[n])
            g(0,-1,1/rsrc); inj(0,V/rsrc)
            for (a,c,C,_),vv,R in zip(Cs,vc,(.005,esr)):       # C + R as a companion model
                x=1/(R+h/C); g(a,c,x); inj(a,x*vv); inj(c,-x*vv)
            for nme,a,c,Lv in L: x=h/Lv; g(a,c,x); inj(a,-iL[nme]); inj(c,iL[nme])
            g(1,3,ge); g(6,-1,gs)
            if dio:
                if on: x=1/dio[1]; g(5,3,x); inj(5,x*dio[0]); inj(3,-x*dio[0])
                else: g(5,3,1e-6)
            nv=np.linalg.solve(A,b)
            if not dio: break
            want=(nv[5]-nv[3])>dio[0]
            if want==on: break
            on=want
        for nme,a,c,Lv in L: iL[nme]+=h/Lv*((nv[a] if a>=0 else 0)-(nv[c] if c>=0 else 0))
        for j,((a,c,C,_),R) in enumerate(zip(Cs,(.005,esr))): i=(nv[a]-nv[c]-vc[j])/(R+h/C); vc[j]+=h*i/C
        v=nv; ie=(v[1]-v[3])*ge
        if trip_t is None:
            q=q+h if ie>min(3*lim,22.2) else 0
            if q>=trip: trip_t=t
        out.append((t-t0,v[1],v[3],ie,iL['lead'],iL.get('d',0)))
    return np.array(out)
def m(o,h=1e-9): return dict(out_min=o[:,2].min(),t08=(o[:,2]<-.8).sum()*h*1e6,t03=(o[:,2]<-.3).sum()*h*1e6,in_min=o[:,1].min(),in_max=o[:,1].max(),ie=o[:,3].max(),il=o[:,4].max(),idd=o[:,5].max())
D={'2x PMEG3020':(.32,.03,.6e-9),'SS34':(.35,.035,1.5e-9)}
if __name__=='__main__':
    # check: LC ring with no diode, eFuse open from the start -> i_pk = V*sqrt(C/L), first dip about -V
    o=sim(V=10,lim=1e-9,trip=0,cout=1e-6,dio=None,lead=1e-6,rs=1e-4,esr=1e-4,T=6e-6); print('check: peak %.2fA (theory 10.0), dip %.2fV (theory -10.0)'%(o[:,4].max(),o[:,2].min()))
    for nm,V,lim,cin,co,dio in(('Mini 12V',12,2.5,12e-6,1.5e-6,'2x PMEG3020'),('Mini 5V',5,2.5,14e-6,1.9e-6,'2x PMEG3020'),('Mini 12V no diode',12,2.5,12e-6,1.5e-6,None),('Midi RAW 12V',12,1.0,5e-6,4.5e-6,'SS34'),('Midi 5V',5,1.0,30e-6,8e-6,'SS34'),('Midi 3V3',3.3,1.,30e-6,9e-6,'SS34')):
        for lw in(20e-9,100e-9,500e-9):
            for esr in (.005,.2):
                o=m(sim(V=V,lim=lim,cin=cin,cout=co,dio=D.get(dio),lead=lw,esr=esr)); print(f"{nm:18s} lead {lw*1e9:3.0f}nH esr {esr*1e3:3.0f}m OUT min {o['out_min']:6.2f}V <-0.8V {o['t08']:5.2f}us <-0.3V {o['t03']:5.2f}us IN {o['in_min']:.1f}-{o['in_max']:.1f}V eFuse {o['ie']:.0f}A lead {o['il']:.0f}A diode {o['idd']:.0f}A",flush=True)
