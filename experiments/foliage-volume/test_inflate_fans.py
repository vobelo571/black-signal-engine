import math,unittest
import inflate_fans as f
import normal_cards as m
P={0:(-1,-1,0),1:(1,-1,0),2:(1,1,0),3:(-1,1,0),4:(0,0,.2)}
T=[(0,1,4),(1,2,4),(2,3,4),(3,0,4)]
class Test(unittest.TestCase):
    def test_depth_and_rotation(self):
        after,center,old,new,height=f.inflate(P,T,1.5)
        self.assertEqual(center,4);self.assertAlmostEqual(after[4][2],.3,places=7)
        for i in range(4):self.assertEqual(P[i],after[i])
        for i in P:
            self.assertLess(math.dist(f.rotate(old[i],old[i],new[i]),new[i]),1e-10)
            for vec in [(2,0,0),(0,2,0),(0,0,2)]:
                rotated=f.rotate(vec,old[i],new[i]);self.assertAlmostEqual(m.dot(rotated,rotated),4)
            a,b,c=[f.rotate(v,old[i],new[i]) for v in [(1,0,0),(0,1,0),(0,0,1)]]
            self.assertGreater(m.dot(m.cross(a,b),c),.99999)
    def test_reject(self):
        for factor in (0,1.7,float('nan')):
            with self.assertRaises(ValueError):f.inflate(P,T,factor)
        with self.assertRaises(ValueError):f.inflate(P,T[:3],1.5)
        broken=dict(P);broken[4]=(0,0,0)
        with self.assertRaises(ValueError):f.inflate(broken,T,1.5)
    def test_bounds(self):
        self.assertFalse(f.inside((0,0,.3),(-1,-1,0,1,1,.2)))
        self.assertTrue(f.inside((0,0,.2),(-1,-1,0,1,1,.2)))
if __name__=='__main__':unittest.main()
