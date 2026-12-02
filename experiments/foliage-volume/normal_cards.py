"""Authored, conservative X-Ray normals-only pilot; never modifies source files.
Only isolated planar disk cards with 3..16 vertices, exact shaders, static trees.
No additional geometry; this changes lighting, not silhouette/parallax/shadows.
"""
import argparse, collections, hashlib, json, math, struct
from pathlib import Path

def chunks(data, start=0, end=None):
    end=len(data) if end is None else end
    result={}
    while start<end:
        if start+8>end: raise ValueError('truncated chunk')
        key,size=struct.unpack_from('<II',data,start); start+=8
        if key&0x80000000 or start+size>end or key in result: raise ValueError('unsupported/corrupt chunk')
        result[key]=(start,start+size);start+=size
    return result

def metadata(data):
    top=chunks(data);s,e=top[2];n=struct.unpack_from('<I',data,s)[0]
    shaders=data[s+4:e].split(b'\0')[:n]
    if len(shaders)!=n: raise ValueError('missing shaders')
    records=[]
    for ident,(s,e) in chunks(data,*top[3]).items():
        fields=chunks(data,s,e)
        if 1 not in fields: continue
        hs,he=fields[1]
        if he-hs<44: raise ValueError('short OGF header')
        version,kind,shader=struct.unpack_from('<BBH',data,hs)
        if version!=4 or shader>=n: raise ValueError('unknown OGF version/shader')
        material=shaders[shader].decode('cp1251').split('/',1)
        record=dict(id=ident,kind=kind,shader=material[0],texture=material[1] if len(material)>1 else '')
        if kind in (7,11):
            if 12 not in fields or fields[12][1]-fields[12][0]<64: raise ValueError('missing tree transform')
            matrix=struct.unpack_from('<16f',data,fields[12][0])
            if not all(math.isfinite(x) for x in matrix):raise ValueError('nonfinite tree transform')
            record['scale_bound']=math.sqrt(sum(matrix[k]**2 for k in (0,1,2,4,5,6,8,9,10)))
            if record['scale_bound']<1e-10:raise ValueError('degenerate tree transform')
        if 9 in fields: raise ValueError('embedded child visuals require explicit ownership audit')
        if 2 in fields:
            a,b=fields[2];texture_fields=data[a:b].split(b'\0')
            if len(texture_fields)<2: raise ValueError('invalid texture override')
            record['shader']=texture_fields[1].decode('cp1251')
            record['texture']=texture_fields[0].decode('cp1251')
        if 21 in fields:
            a,b=fields[21]
            if b-a!=24: raise ValueError('unknown GCONTAINER')
            record['range']=struct.unpack_from('<6I',data,a)
        elif 7 in fields:
            a,b=fields[7]
            if b-a!=12: raise ValueError('unknown VCONTAINER')
            # Older split containers still reserve vertices against mixed use.
            vi,base,count=struct.unpack_from('<3I',data,a)
            record['range']=(vi,base,count,-1,0,0)
        records.append(record)
    return records

def buffers(data):
    top=chunks(data);vb=[];ib=[]
    sizes={0:4,1:8,2:12,3:16,4:4,5:4,6:4,7:8,8:4,9:4,10:8,11:4,12:8,13:4,14:4,15:4,16:8}
    pos,end=top[9];count=struct.unpack_from('<I',data,pos)[0];pos+=4
    for _ in range(count):
        decl=[];stride=0
        while True:
            entry=struct.unpack_from('<HHBBBB',data,pos);pos+=8
            if entry[0]==255: break
            stream,offset,typ,method,usage,index=entry
            if stream!=0 or typ not in sizes: raise ValueError('unsupported declaration')
            stride=max(stride,offset+sizes[typ]);decl.append(entry)
        n=struct.unpack_from('<I',data,pos)[0];pos+=4
        if pos+n*stride>end: raise ValueError('VB overflow')
        vb.append(dict(offset=pos,count=n,stride=stride,decl=decl));pos+=n*stride
    if pos!=end: raise ValueError('VB trailing bytes')
    pos,end=top[10];count=struct.unpack_from('<I',data,pos)[0];pos+=4
    for _ in range(count):
        n=struct.unpack_from('<I',data,pos)[0];pos+=4
        if pos+n*2>end: raise ValueError('IB overflow')
        ib.append(dict(offset=pos,count=n));pos+=n*2
    if pos!=end: raise ValueError('IB trailing bytes')
    return vb,ib

def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def unit(a):
    length=math.sqrt(dot(a,a))
    if not math.isfinite(length) or length<1e-10: raise ValueError('degenerate vector')
    return tuple(x/length for x in a)
def decode(data,offset): return tuple(data[offset+k]/255*4-2 for k in (2,1,0))
def encode(value): return bytes(max(0,min(255,round((value[k]*.25+.5)*255))) for k in (2,1,0))

def planar_disk(triangles, positions):
    edges=collections.defaultdict(list)
    first=triangles[0]
    plane=unit(cross(sub(positions[first[1]],positions[first[0]]),sub(positions[first[2]],positions[first[0]])))
    for tri in triangles:
        if len(set(tri))!=3: raise ValueError('degenerate_triangle')
        n=unit(cross(sub(positions[tri[1]],positions[tri[0]]),sub(positions[tri[2]],positions[tri[0]])))
        if dot(plane,n)<.999: raise ValueError('folded_or_reversed')
        for i in range(3):
            a,b=tri[i],tri[(i+1)%3];edges[tuple(sorted((a,b)))].append((a,b))
    if max(abs(dot(plane,sub(p,positions[first[0]]))) for p in positions.values())>1e-5: raise ValueError('nonplanar')
    if len(positions)-len(edges)+len(triangles)!=1: raise ValueError('not_disk')
    boundary=[]
    for key,uses in edges.items():
        if len(uses)==1:boundary.append(uses[0])
        elif len(uses)!=2 or uses[0]!=tuple(reversed(uses[1])):raise ValueError('nonmanifold_edge')
    outgoing=dict(boundary)
    if len(outgoing)!=len(boundary) or len({b for a,b in boundary})!=len(boundary):raise ValueError('branching_boundary')
    start=boundary[0][0];visited=set();current=start
    while current not in visited:
        visited.add(current)
        if current not in outgoing:raise ValueError('broken_boundary')
        current=outgoing[current]
    if current!=start or len(visited)!=len(boundary):raise ValueError('multiple_boundary_loops')
    # Projection preserves winding. Reject geometric crossings independently
    # from index topology, including any disjoint triangle edges.
    axis=max(range(3),key=lambda k:abs(plane[k]));axes=[k for k in range(3) if k!=axis]
    points={i:tuple(p[k] for k in axes) for i,p in positions.items()}
    def orient(a,b,c):return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    if len(set(points.values()))!=len(points):raise ValueError('coincident_vertices')
    all_edges=list(edges)
    for i,(a,b) in enumerate(all_edges):
        for c,d in all_edges[i+1:]:
            if {a,b}&{c,d}:continue
            x,y,z,w=points[a],points[b],points[c],points[d]
            oa,ob,oc,od=orient(x,y,z),orient(x,y,w),orient(z,w,x),orient(z,w,y)
            if oa*ob<=0 and oc*od<=0 and max(min(x[0],y[0]),min(z[0],w[0]))<=min(max(x[0],y[0]),max(z[0],w[0])) and max(min(x[1],y[1]),min(z[1],w[1]))<=min(max(x[1],y[1]),max(z[1],w[1])):
                raise ValueError('crossing_edges')
    return plane

TREE_DECL=[(0,0,2,0,0,0),(0,12,4,0,3,0),(0,16,4,0,6,0),(0,20,4,0,7,0),(0,24,7,0,5,0)]

def patch(level,geom,allowed,strength=.20,max_world_radius=8.):
    if not 0<strength<=.35: raise ValueError('strength outside conservative range')
    if not .1<=max_world_radius<=32: raise ValueError('invalid world radius cap')
    records=metadata(level);vb,ib=buffers(geom)
    groups=collections.defaultdict(list)
    for record in records:
        if 'range' in record: groups[record['range']].append(record)
    out=bytearray(geom);changed=set();reasons=collections.Counter();cards=0;ranges=0;instances=0;vertex_total=0;range_reports=[]
    for key,owners in groups.items():
        vi,base,count,ii,ibase,icount=key
        if any(o['kind']!=7 or o['shader'] not in allowed for o in owners): continue
        if ii<0 or vi>=len(vb) or ii>=len(ib): raise ValueError('invalid range')
        v=vb[vi];indices=ib[ii]
        if base+count>v['count'] or ibase+icount>indices['count'] or icount%3: raise ValueError('range overflow')
        if v['stride']!=32 or v['decl']!=TREE_DECL: reasons['unsupported_vertex_format']+=1;continue
        overlap=any(other!=key and other[0]==vi and max(base,other[1])<min(base+count,other[1]+other[2]) for other in groups)
        if overlap: reasons['overlapping_vertex_range']+=1;continue
        idx=struct.unpack_from('<'+'H'*icount,geom,indices['offset']+ibase*2)
        if idx and max(idx)>=count: raise ValueError('local index overflow')
        triangles=[idx[i:i+3] for i in range(0,len(idx),3)]
        uses=collections.defaultdict(set)
        for tid,tri in enumerate(triangles):
            for vertex in tri: uses[vertex].add(tid)
        visited=set();range_cards=0
        for tid,tri in enumerate(triangles):
            if tid in visited: continue
            component=set();pending=[tid]
            while pending:
                t=pending.pop()
                if t in component: continue
                component.add(t)
                for vertex in triangles[t]: pending.extend(uses[vertex]-component)
            visited.update(component)
            verts=sorted({vertex for t in component for vertex in triangles[t]})
            if not 3<=len(verts)<=16: reasons['component_size']+=1;continue
            offsets={i:v['offset']+(base+i)*32 for i in verts}
            positions={i:struct.unpack_from('<3f',geom,offsets[i]) for i in verts}
            if not all(math.isfinite(x) for p in positions.values() for x in p): reasons['nonfinite']+=1;continue
            try:
                plane=planar_disk([triangles[t] for t in sorted(component)],positions)
                center=tuple(sum(p[k] for p in positions.values())/len(verts) for k in range(3))
                radius=max(math.sqrt(dot(sub(p,center),sub(p,center))) for p in positions.values())
                if radius*min(o['scale_bound'] for o in owners)<.005 or radius*max(o['scale_bound'] for o in owners)>max_world_radius: raise ValueError('world_size_outside_pilot')
                prepared={};reference_normal=None
                for i in verts:
                    offset=offsets[i];n=unit(decode(geom,offset+12));t=unit(decode(geom,offset+16));oldb=unit(decode(geom,offset+20))
                    if abs(dot(n,plane))<.98: raise ValueError('authored_nonflat_normals')
                    if reference_normal is not None and dot(reference_normal,n)<.98: raise ValueError('inconsistent_authored_orientation')
                    reference_normal=n
                    if abs(dot(cross(n,t),oldb))<.5:raise ValueError('degenerate_authored_frame')
                    radial=sub(positions[i],center)
                    radial=sub(radial,tuple(n[k]*dot(n,radial) for k in range(3)))
                    normal=unit(tuple(n[k]+strength*radial[k]/radius for k in range(3)))
                    tangent=unit(sub(t,tuple(normal[k]*dot(normal,t) for k in range(3))))
                    sign=-1 if dot(cross(n,t),oldb)<0 else 1
                    binormal=tuple(x*sign for x in cross(normal,tangent))
                    prepared[i]=(encode(normal),encode(tangent),encode(binormal))
                for i,basis in prepared.items():
                    for relative,value in zip((12,16,20),basis):
                        offset=offsets[i]+relative
                        out[offset:offset+3]=value;changed.update(range(offset,offset+3))
                cards+=1;range_cards+=1;vertex_total+=len(verts)
            except ValueError as error: reasons[str(error)]+=1
        if range_cards:
            ranges+=1;instances+=len(owners)
            range_reports.append(dict(range=key,cards=range_cards,visual_ids=[o['id'] for o in owners],textures=sorted({o['texture'] for o in owners})))
    actual=[i for i,(before,after) in enumerate(zip(geom,out)) if before!=after]
    if len(out)!=len(geom) or any(i not in changed for i in actual): raise AssertionError('unexpected byte mutation')
    report=dict(status='GENERATED_NOT_ACTIVATED',cards=cards,vertices=vertex_total,ranges=ranges,instances=instances,
                changed_bytes=len(actual),rejected=dict(reasons),strength=strength,
                max_world_radius=max_world_radius,radius_filter='0.005..configured cap world units, conservative Frobenius bound over all instances',range_details=range_reports,
                eligible_leaf_static_instances=sum(r['kind']==7 and r['shader'] in allowed for r in records),
                eligible_leaf_static_ranges=sum(all(r['kind']==7 and r['shader'] in allowed for r in owners) for owners in groups.values()),
                source_level_sha256=hashlib.sha256(level).hexdigest(),source_geom_sha256=hashlib.sha256(geom).hexdigest(),
                output_geom_sha256=hashlib.sha256(out).hexdigest(),
                invariants=dict(level_byte_identical=True,geometry_length_identical=True,
                                only_ntb_rgb_modified=True,positions_uv_indices_alpha_hemi_wind_unchanged=True),
                limitations=['Isolated static leaf cards only; no grass/details, progressive trees or far impostors.',
                             'Changes shading normals only; silhouette, parallax and geometric shadows remain flat.',
                             'Same geometry/shader instructions does not replace measured game performance and visual QA.'])
    return bytes(out),report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--level',type=Path,required=True);p.add_argument('--geom',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True);p.add_argument('--shader',action='append',required=True)
    p.add_argument('--strength',type=float,default=.20)
    p.add_argument('--max-world-radius',type=float,default=8.);a=p.parse_args()
    if a.output.exists(): raise SystemExit('Output directory must not already exist')
    for source in (a.level,a.geom):
        if a.output.resolve().is_relative_to(source.parent.resolve()): raise SystemExit('Output cannot be inside source directory')
    level=a.level.read_bytes();geom=a.geom.read_bytes();output,report=patch(level,geom,set(a.shader),a.strength,a.max_world_radius)
    a.output.mkdir(parents=True)
    (a.output/'level').write_bytes(level);(a.output/'level.geom').write_bytes(output)
    (a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:report[k] for k in ('status','cards','vertices','ranges','changed_bytes')}))
