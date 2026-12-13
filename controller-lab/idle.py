"""Read-only XInput neutral survey. Never treats a held stick as a center."""
import ctypes as c
import math, time
get = c.WinDLL('XInput1_4.dll').XInputGetState
class Sample(c.Structure):
    _fields_ = [('packet', c.c_uint32), ('buttons', c.c_uint16), ('lt', c.c_ubyte), ('rt', c.c_ubyte)] + [(k,c.c_int16) for k in ['lx','ly','rx','ry']]
pads = [[] for _ in range(4)]
for _ in range(300):
    for i, samples in enumerate(pads):
        s = Sample()
        if get(i,c.byref(s)) == 0:
            samples.append(s)
    time.sleep(.01)
for i, samples in enumerate(pads):
    if not samples:
        print(i,'offline')
        continue
    def radii(side):
        return [math.hypot(getattr(s,side+'x'),getattr(s,side+'y'))/32767 for s in samples]
    l,r = radii('l'),radii('r')
    t = [max(getattr(s,key) for s in samples) for key in ['lt','rt']]
    ok = len(samples)==300 and max(l+r)<.15 and max(t)<8 and not any(s.buttons for s in samples)
    print(i, len(samples),len(set(s.packet for s in samples)), 'LS',min(l),max(l),'RS',min(r),max(r),'LT RT',t,'quiet',ok)
