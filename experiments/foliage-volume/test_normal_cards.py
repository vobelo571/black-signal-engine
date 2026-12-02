import json,struct,unittest
import normal_cards as m

def chunk(key,value): return struct.pack('<II',key,len(value))+value
def fixture(kind=7,indices=(0,1,2,0,2,3),extra_owner=False):
    shader=b'flora\\leaf_wave/test\0'
    header=struct.pack('<BBH',4,kind,0)+bytes(40)
    visual=chunk(1,header)+chunk(21,struct.pack('<6I',0,0,4,0,0,len(indices)))+chunk(12,struct.pack('<16f',1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1))
    visuals=chunk(0,visual)
    if extra_owner: visuals+=chunk(1,chunk(1,struct.pack('<BBH',4,0,0)+bytes(40))+chunk(21,struct.pack('<6I',0,0,4,0,0,len(indices))))
    level=chunk(2,struct.pack('<I',1)+shader)+chunk(3,visuals)
    vertices=bytearray()
    for x,y in ((-.2,-.2),(.2,-.2),(.2,.2),(-.2,.2)):
        vertices+=struct.pack('<3f',x,y,0)
        for normal,alpha in (((0,0,1),77),((1,0,0),88),((0,1,0),99)):
            vertices+=m.encode(normal)+bytes([alpha])
        vertices+=struct.pack('<4h',int(x*100),int(y*100),123,456)
    declaration=b''.join(struct.pack('<HHBBBB',*d) for d in m.TREE_DECL)+struct.pack('<HHBBBB',255,0,17,0,0,0)
    geom=chunk(9,struct.pack('<I',1)+declaration+struct.pack('<I',4)+vertices)+chunk(10,struct.pack('<II',1,len(indices))+struct.pack('<'+'H'*len(indices),*indices))
    return level,geom

class Test(unittest.TestCase):
    def test_packed_bgr_known_bytes(self):
        # D3DCOLOR bytes B,G,R,A; unpack_D3DCOLOR swizzles bgra;
        # unpack_bx4 applies value/255*4-2 (not conventional *2-1).
        n=m.unit(m.decode(bytes([128,128,191,77]),0))
        self.assertGreater(n[0],.999)
        self.assertLess(abs(n[2]),.009)
        self.assertEqual(m.encode((1,0,0)),bytes([128,128,191]))
    def test_triangle(self):
        level,geom=fixture(indices=(0,1,2));out,r=m.patch(level,geom,{'flora\\leaf_wave'})
        self.assertEqual(r['cards'],1);self.assertEqual(r['vertices'],3)
        vb,_=m.buffers(geom);off=vb[0]['offset']+3*32
        self.assertEqual(geom[off:off+32],out[off:off+32])
    def test_world_transform_cap(self):
        level,geom=fixture();level=bytearray(level)
        visual=m.chunks(level,*m.chunks(level)[3])[0]
        offset=m.chunks(level,*visual)[12][0]
        for axis in (0,5,10):struct.pack_into('<f',level,offset+axis*4,100.)
        out,r=m.patch(bytes(level),geom,{'flora\\leaf_wave'},max_world_radius=8)
        self.assertEqual(out,geom)
        self.assertEqual(r['rejected']['world_size_outside_pilot'],1)
    def test_planar_disk_guards(self):
        pos={0:(0,0,0),1:(1,0,0),2:(1,1,0),3:(0,1,0),4:(.5,.5,0)}
        self.assertEqual(m.planar_disk([(0,1,4),(1,2,4),(2,3,4),(3,0,4)],pos),(0,0,1))
        with self.assertRaises(ValueError): m.planar_disk([(0,1,4),(1,2,4),(2,3,4),(0,3,4)],pos)
        changed=dict(pos);changed[4]=(.5,.5,.1)
        with self.assertRaises(ValueError): m.planar_disk([(0,1,4),(1,2,4),(2,3,4),(3,0,4)],changed)
    def test_patch(self):
        level,geom=fixture();out,r=m.patch(level,geom,{'flora\\leaf_wave'})
        self.assertEqual(r['cards'],1);self.assertEqual(len(out),len(geom))
        vb,_=m.buffers(geom);base=vb[0]['offset']
        for i in range(4):
            off=base+i*32
            self.assertEqual(geom[off:off+12],out[off:off+12])
            self.assertEqual(geom[off+24:off+32],out[off+24:off+32])
            for k in (15,19,23): self.assertEqual(geom[off+k],out[off+k])
            n,t,b=(m.unit(m.decode(out,off+k)) for k in (12,16,20))
            self.assertLess(abs(m.dot(n,t)),.025)
            self.assertGreater(m.dot(m.cross(n,t),b),.99)
            self.assertGreater(n[2],.97)
        self.assertEqual(m.chunks(geom),m.chunks(out))
    def test_rejections(self):
        for kwargs in ({'kind':11},{'extra_owner':True},{'indices':(0,1,2,0,2,3,0,1,3)}):
            level,geom=fixture(**kwargs);out,r=m.patch(level,geom,{'flora\\leaf_wave'})
            self.assertEqual(out,geom);self.assertEqual(r['cards'],0)
    def test_unknown_shader(self):
        level,geom=fixture();self.assertEqual(m.patch(level,geom,{'unknown'})[0],geom)
    def test_strength(self):
        for value in (0,-1,.4,float('nan')):
            with self.assertRaises(ValueError): m.patch(*fixture(),{'flora\\leaf_wave'},value)
if __name__=='__main__': unittest.main()
