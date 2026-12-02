"""Isolated known-bush depth pilot: existing centers only, fixed indices/bounds."""
import argparse,collections,hashlib,json,math,struct
from pathlib import Path
import normal_cards as m

LEVEL_SHA='878a4f068c235635bea056007b08472e9b159a923a289bb18919aa7d1f0263fe'
GEOM_SHA='baf5a15015b1b981133dce44c3525ca8d1491a3ceb7ac8811f40a53b34400b51'
MATERIAL='lfo\\lfo_trees\\bushes\\trees_bushes_00'
def sha(b):return hashlib.sha256(b).hexdigest()
def scale(v,s):return tuple(x*s for x in v)
def add(a,b):return tuple(x+y for x,y in zip(a,b))
def weighted_normals(positions,triangles):
    normals={i:(0.,0.,0.) for i in positions};directions=[]
    for tri in triangles:
        n=m.cross(m.sub(positions[tri[1]],positions[tri[0]]),m.sub(positions[tri[2]],positions[tri[0]]))
        directions.append(m.unit(n))
        for i in tri:normals[i]=add(normals[i],n)
    if min(m.dot(a,b) for a in directions for b in directions)<=0:raise ValueError('folded_over_or_reversed')
    return {i:m.unit(n) for i,n in normals.items()}
def rotate(vector,old,new):
    cosine=m.dot(old,new)
    if cosine<-.999:raise ValueError('antiparallel_rotation')
    axis=m.cross(old,new)
    return add(add(vector,m.cross(axis,vector)),scale(m.cross(axis,m.cross(axis,vector)),1/(1+cosine)))
def inflate(positions,triangles,factor):
    if not 1<=factor<=1.6:raise ValueError('factor must be 1..1.6')
    if len(positions)!=5 or len(triangles)!=4:raise ValueError('not_five_vertex_four_face_fan')
    common=set(triangles[0]).intersection(*(set(t) for t in triangles[1:]))
    if len(common)!=1:raise ValueError('no_unique_fan_center')
    center=common.pop();outer=sorted(set(positions)-{center});edges=collections.Counter()
    for t in triangles:
        if len(set(t))!=3:raise ValueError('degenerate_triangle')
        for j in range(3):edges[tuple(sorted((t[j],t[(j+1)%3])))]+=1
    if sorted(edges.values())!=[1,1,1,1,2,2,2,2]:raise ValueError('nonmanifold_fan')
    boundary=[edge for edge,n in edges.items() if n==1]
    if any(center in edge for edge in boundary) or any(sum(i in edge for edge in boundary)!=2 for i in outer):raise ValueError('invalid_boundary')
    plane=m.unit(m.cross(m.sub(positions[outer[1]],positions[outer[0]]),m.sub(positions[outer[2]],positions[outer[0]])))
    # Exported float32 corners deviate up to 2.45e-5 local units from a plane.
    # Permit 1e-4 (submillimeter here), without moving any boundary vertex.
    if max(abs(m.dot(plane,m.sub(positions[i],positions[outer[0]]))) for i in outer)>1e-4:raise ValueError('nonplanar_boundary')
    old_height=m.dot(plane,m.sub(positions[center],positions[outer[0]]))
    if abs(old_height)<1e-5:raise ValueError('no_existing_depth')
    result=dict(positions);result[center]=add(positions[center],scale(plane,(factor-1)*old_height))
    # Actual written precision is float32, not the Python calculation precision.
    result[center]=struct.unpack('<3f',struct.pack('<3f',*result[center]))
    return result,center,weighted_normals(positions,triangles),weighted_normals(result,triangles),abs(old_height)
def inside(point,bounds,tolerance=1e-5):return all(bounds[k]-tolerance<=point[k]<=bounds[k+3]+tolerance for k in range(3))
def transform(point,matrix):return tuple(sum(point[j]*matrix[j*4+k] for j in range(3))+matrix[12+k] for k in range(3))

def patch(level,geom,factor=1.5):
    if sha(level)!=LEVEL_SHA or sha(geom)!=GEOM_SHA:raise ValueError('unknown source SHA256')
    records=m.metadata(level);target=next(r for r in records if r['id']==8634);key=target['range']
    owners=[r for r in records if r.get('range')==key]
    if any(r['kind']!=7 or r['shader']!='flora\\leaf_wave' or r['texture']!=MATERIAL for r in owners):raise ValueError('mixed material owners')
    vi,base,n,ii,start,count=key
    if any(r.get('range') and r['range']!=key and r['range'][0]==vi and max(base,r['range'][1])<min(base+n,r['range'][1]+r['range'][2]) for r in records):raise ValueError('overlapping shared range')
    vb,ib=m.buffers(geom);v=vb[vi]
    if v['decl']!=m.TREE_DECL or n!=300 or count!=720:raise ValueError('unknown vertex format/count')
    positions={i:struct.unpack_from('<3f',geom,v['offset']+(base+i)*32) for i in range(n)}
    bounds=tuple(min(p[k] for p in positions.values()) for k in range(3))+tuple(max(p[k] for p in positions.values()) for k in range(3))
    visual_chunks=m.chunks(level,*m.chunks(level)[3]);owner_bounds=[]
    for owner in owners:
        chunks=m.chunks(level,*visual_chunks[owner['id']]);h=chunks[1][0]
        owner_bounds.append((struct.unpack_from('<16f',level,chunks[12][0]),struct.unpack_from('<6f',level,h+4)))
    indices=struct.unpack_from('<'+'H'*count,geom,ib[ii]['offset']+2*start)
    triangles=[indices[i:i+3] for i in range(0,count,3)];uses=collections.defaultdict(set)
    for t,tri in enumerate(triangles):
        for i in tri:uses[i].add(t)
    seen=set();output=bytearray(geom);allowed=set();accepted=[];rejected=collections.Counter()
    for tid in range(len(triangles)):
        if tid in seen:continue
        component=set();todo=[tid]
        while todo:
            t=todo.pop()
            if t in component:continue
            component.add(t)
            for i in triangles[t]:todo.extend(uses[i]-component)
        seen.update(component);tris=[triangles[t] for t in sorted(component)];vertices={i for tri in tris for i in tri}
        try:
            before={i:positions[i] for i in vertices};after,center,old_n,new_n,height=inflate(before,tris,factor)
            if not inside(after[center],bounds):raise ValueError('outside_original_range_bbox')
            if any(not inside(transform(after[center],matrix),box) for matrix,box in owner_bounds):raise ValueError('outside_original_instance_bbox')
            frames={}
            for i in vertices:
                off=v['offset']+(base+i)*32;rotated=[]
                for shift in (12,16,20):
                    authored=m.decode(geom,off+shift);length=math.sqrt(m.dot(authored,authored))
                    if not .5<length<2.1:raise ValueError('unexpected_packed_vector_magnitude')
                    value=rotate(authored,old_n[i],new_n[i])
                    if max(abs(x) for x in value)>2.00001:raise ValueError('packed_rotation_out_of_range')
                    rotated.append(m.encode(value))
                frames[i]=rotated
            off=v['offset']+(base+center)*32
            if factor!=1:
                output[off:off+12]=struct.pack('<3f',*after[center]);allowed.update(range(off,off+12))
                for i,frame in frames.items():
                    off=v['offset']+(base+i)*32
                    for shift,value in zip((12,16,20),frame):output[off+shift:off+shift+3]=value;allowed.update(range(off+shift,off+shift+3))
            accepted.append(dict(center=center,vertices=sorted(vertices),old_local_depth=height,new_local_depth=height*factor))
        except ValueError as error:rejected[str(error)]+=1
    actual=[i for i,(a,b) in enumerate(zip(geom,output)) if a!=b]
    if len(output)!=len(geom) or any(i not in allowed for i in actual):raise AssertionError('unexpected byte change')
    return bytes(output),dict(status='GENERATED_NOT_ACTIVATED',factor=factor,target_visual=8634,
        material=MATERIAL,shared_instances=len(owners),source_level_sha256=sha(level),source_geom_sha256=sha(geom),
        output_geom_sha256=sha(output),accepted_fans=len(accepted),rejected=dict(rejected),changed_bytes=len(actual),fans=accepted,
        invariants={'same_geometry_sizes_counts_indices':True,'outer_corners_unchanged':True,'level_metadata_byte_identical':True,
                    'original_range_and_all_instance_bounds_preserved':True,'alpha_hemi_uv_wind_unchanged':True,
                    'authored_frames_minimally_rotated_preserving_magnitude':True})
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('level','geom','output'):p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--factor',type=float,default=1.5);a=p.parse_args()
    if a.output.exists():raise SystemExit('Output directory must be new')
    if any(a.output.resolve().is_relative_to(source.parent.resolve()) for source in (a.level,a.geom)):raise SystemExit('Output inside source directory rejected')
    level=a.level.read_bytes();geom=a.geom.read_bytes();out,report=patch(level,geom,a.factor)
    a.output.mkdir(parents=True);(a.output/'level').write_bytes(level);(a.output/'level.geom').write_bytes(out)
    (a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:report[k] for k in ('accepted_fans','rejected','changed_bytes','output_geom_sha256')}))
