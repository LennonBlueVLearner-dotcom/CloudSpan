"""Author a new demonstration level under a disposable, editor-only project."""
from pathlib import Path
import math
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
if not (root / 'StationForge.uproject').is_file() or (root / "Content/SpanStation").exists():
    raise RuntimeError("Run only inside a fresh directory from Station.ps1 -Mode Create.")
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
editor = u.get_editor_subsystem(u.LevelEditorSubsystem)
tools = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
base = '/Game/SpanStation'
paint = base + '/Paint'


def require(x, label):
    if not x:
        raise RuntimeError(label)
    return x


def colour(h):
    return u.LinearColor(*[((int(h[i:i+2],16)/255 + .055)/1.055)**2.4 for i in (0,2,4)],1.)


def palette():
    master = tools.create_asset('M_Enamel',paint,u.Material,u.MaterialFactoryNew())
    c = edit.create_material_expression(master,u.MaterialExpressionVectorParameter,-780,0)
    c.set_editor_property('parameter_name','Paint')
    c.set_editor_property('default_value',colour('FFF3CC'))
    require(edit.connect_material_property(c,'',u.MaterialProperty.MP_BASE_COLOR),'colour')
    rough = edit.create_material_expression(master,u.MaterialExpressionConstant,-370,190)
    rough.set_editor_property('r',.77)
    require(edit.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS),'roughness')
    glow = edit.create_material_expression(master,u.MaterialExpressionMultiply,-370,40)
    glow.set_editor_property('const_b',.37)
    require(edit.connect_material_expressions(c,'',glow,'A'),'glow input')
    require(edit.connect_material_property(glow,'',u.MaterialProperty.MP_EMISSIVE_COLOR),'glow')
    edit.recompile_material(master)
    require(assets.save_loaded_asset(master,False),'enamel')
    choices = dict(Ink='193342',Rubber='101C28',Cream='FFF1CE',Teal='16817F',Amber='FFAD20',
                   Sea='179495',Blue='23759B',Mint='54DEB3',Red='EF5531',Glow='FFF8AF',Glass='236382',
                   Deck='536E7A',Wall='3D5F72',Edge='2B4554',White='E9F8E7',Apricot='EA8034',Deep='095364',
                   GreenLane='17726C',RedLane='9E432D',Trim='A6C7BE',Safety='FFCC36')
    result = {}
    for name, tint in choices.items():
        mat = tools.create_asset('M_'+name,paint,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
        edit.set_material_instance_parent(mat,master)
        require(edit.set_material_instance_vector_parameter_value(mat,'Paint',colour(tint)),name)
        edit.update_material_instance(mat)
        require(assets.save_loaded_asset(mat,False),'save '+name)
        result[name] = mat
    return result


mats = palette()
require(u.StationGraphLibrary.make_station_classes(),'generate station blueprints')
require(editor.new_level(base+'/L_Inspection'),'create map')
meshes = {shape:assets.load_asset('/Engine/BasicShapes/'+shape) for shape in ['Cube','Cylinder','Sphere','Cone']}


def spawn(cls, p, pitch=0., yaw=0., roll=0., label=None, group=None):
    r = u.Rotator(roll=roll,pitch=pitch,yaw=yaw)
    obj = require(actors.spawn_actor_from_class(cls,u.Vector(*p),r,False),'spawn '+str(cls))
    if label:
        obj.set_actor_label(label)
        obj.set_editor_property('tags',[label])
    if group:
        obj.set_folder_path(group)
    return obj


def shape(p, size, material, mesh='Cube', yaw=0., pitch=0., roll=0., collision=False,
          label=None, group='Apron', dynamic=False, shadows=True):
    actor = spawn(u.StaticMeshActor,p,pitch,yaw,roll,label,group)
    part = actor.get_component_by_class(u.StaticMeshComponent)
    part.set_mobility(u.ComponentMobility.MOVABLE if dynamic else u.ComponentMobility.STATIC)
    part.set_static_mesh(meshes[mesh])
    part.set_material(0,mats[material])
    part.set_cast_shadow(shadows)
    part.set_collision_enabled(u.CollisionEnabled.QUERY_AND_PHYSICS if collision else u.CollisionEnabled.NO_COLLISION)
    actor.set_actor_scale3d(u.Vector(*(v*.01 for v in size)))
    return actor

def procedural(name, fragment, water=False):
    m = tools.create_asset('M_'+name,paint,u.Material,u.MaterialFactoryNew())
    node = edit.create_material_expression(m,u.MaterialExpressionCustom,-620,20)
    titles = ['W','T'] if water else ['P']
    pins = []
    for title in titles:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', title)
        pins.append(pin)
    node.set_editor_property('inputs',pins)
    node.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property('code',fragment)
    node.set_editor_property('description',name)
    if water:
        pos = edit.create_material_expression(m,u.MaterialExpressionWorldPosition,-1020,20)
        tick = edit.create_material_expression(m,u.MaterialExpressionTime,-1010,220)
        require(edit.connect_material_expressions(pos,'',node,'W'),'world')
        require(edit.connect_material_expressions(tick,'',node,'T'),'time')
    else:
        pos = edit.create_material_expression(m,u.MaterialExpressionPreSkinnedPosition,-1190,0)
        via = edit.create_material_expression(m,u.MaterialExpressionVertexInterpolator,-950,0)
        require(edit.connect_material_expressions(pos,'',via,''),'local')
        require(edit.connect_material_expressions(via,'',node,'P'),'paint')
    require(edit.connect_material_property(node,'',u.MaterialProperty.MP_BASE_COLOR),'paint base')
    light = edit.create_material_expression(m,u.MaterialExpressionMultiply,-270,190)
    light.set_editor_property('const_b',.34)
    require(edit.connect_material_expressions(node,'',light,'A'),'colour')
    require(edit.connect_material_property(light,'',u.MaterialProperty.MP_EMISSIVE_COLOR),'shade')
    edit.recompile_material(m)
    require(assets.save_loaded_asset(m,False),'save '+name)
    return m


mats['Basin']=procedural('Basin',"""
float2 p = (float2)W.xy;
float row = floor(p.y / 42.0);
float ripple = 0.5 + 0.5 * sin(0.52 * row + T * 0.38 + 0.0026 * p.x);
float border = smoothstep(100.0,1400.0,length(p*float2(0.8,1.3)));
float3 c = lerp(float3(.012,.171,.263),float3(.018,.365,.38),border);
c *= lerp(.89,1.1,ripple);
float seed=frac(sin(row*41.5)*1684.31);
float nearRow = abs(frac(p.y/42.0)-.4);
float band = abs(frac(p.x/542.0 + seed + T*.028)-.5);
float sparkle = (1.0-smoothstep(.04,.095,nearRow))*(1.0-smoothstep(.04,.122,band));
c+=float3(.14,.28,.26)*sparkle*smoothstep(.35,.92,ripple);
return c;
""",True)
mats['Box']=procedural('Box',"""
float3 d=abs(P)*.02;
float3 stamp=float3(.96,.352,.027);
float3 band=float3(.012,.065,.091);
float3 mark=float3(.97,.91,.56);
float3 c = lerp(stamp,float3(.53,.124,.018),step(.20,d.z)*.21);
float a = d.z>.985 ? d.x : (d.y>.97?d.x:d.y);
if(a>.87)c=stamp*.63;
if(abs(a-.61)<.086 || (d.z>.985 && abs(d.y-.63)<.078)) c=band;
if(d.z>.81 && d.z<.92)c=band;
if(a<.32 && d.z<.23)c=mark;
if(a<.19 && d.z<.084)c=band;
return c;
""")
mats['Container']=procedural('Container',"""
float3 d=abs(P)*.02;
float u=d.y>.98||d.z>.98?d.x:d.y;
float3 c=lerp(float3(.013,.13,.154),float3(.019,.245,.246),smoothstep(.09,.18,abs(frac(u*9.)-.5)));
if(u>.89 || (d.z>.8 && d.z<.98)) c*=.53;
if(u<.34 && d.z<.35)c=float3(.88,.74,.33);
if(u<.21 && d.z<.11)c=float3(.054,.089,.094);
return c;
""")


def sign(text, p, size, label=None, yaw=90., pitch=0., color='FFF5DD', group='Wayfinding', live=False):
    t=spawn(u.TextRenderActor,p,pitch=pitch,yaw=yaw,label=label,group=group)
    part=t.get_component_by_class(u.TextRenderComponent)
    if live:
        part.set_mobility(u.ComponentMobility.MOVABLE)
    part.set_text(text)
    part.set_world_size(size)
    part.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
    part.set_vertical_alignment(u.VerticalTextAligment.EVRTA_TEXT_CENTER)
    part.set_text_render_color(u.Color(r=int(color[0:2],16),g=int(color[2:4],16),b=int(color[4:],16),a=255))
    part.set_cast_shadow(False)
    return t


def post(x,y,z,r,h,colour,group='Wayfinding',**kwargs):
    return shape((x,y,z),(r*2,r*2,h),colour,'Cylinder',group=group,**kwargs)


def meter(y,safe):
    name = 'BP_PostBridge' if safe else 'BP_FrailBridge'
    title = 'A' if safe else 'B'
    line = 'Mint' if safe else 'Red'
    x, yp, z = -875, y-236, 113
    group='Test / '+title
    tilt = 28.
    def panel(dx, dz, depth=0):
        a=math.radians(tilt)
        return (x+dx,yp+math.cos(a)*depth-math.sin(a)*dz,z+math.sin(a)*depth+math.cos(a)*dz)
    for s in (-1,1):
        post(x+s*113,yp,40,10,96,'Rubber',group)
        post(x+s*113,yp,8,18,15,line,group)
    shape(panel(0,0),(26,398,156),'Ink',yaw=90,pitch=tilt,group=group)
    shape(panel(0,56,14),(7,377,8),line,yaw=90,pitch=tilt,group=group)
    shape(panel(-137,-4,14),(9,81,95),line,yaw=90,pitch=tilt,group=group)
    sign(title,panel(-138,-2,20),78,pitch=tilt,color='12334B',group=group)
    sign('%',panel(152,-6,16),56,pitch=tilt,color='FFEFAC',group=group)
    return sign('6.7' if safe else '91.7',panel(16,-4,16),75,label='Meter_'+name,
                pitch=tilt,group=group,live=True)


def railing(y):
    for side in (-1,1):
        base=1160*side
        shape((base,y,36),(699,25,88),'Edge',collision=True,group='Landings')
        for h in (36,76):
            shape((base,y,h),(673,13,11),'Amber',group='Guardrail')
        for i in (-3,-1,1,3):
            shape((base+109*i,y,47),(17,27,99),'Ink',group='Guardrail')
            shape((base+109*i,y,98),(21,30,8),'Safety',group='Guardrail')


def landing(side):
    group='Landings / '+('West' if side<0 else 'East')
    x=1160*side
    shape((x,0,-61),(720,1550,122),'Deck',collision=True,group=group)
    shape((x,0,-290),(680,1520,338),'Wall',group=group)
    shape((x,0,-470),(743,1580,60),'Ink',group=group)
    for y in (-650,0,650):
        post(x,y,-522,156,316,'Rubber',group)
        post(x,y,-563,162,32,'Amber',group)
    shape((x,0,-95),(752,1562,27),'Ink',group=group)
    shape((x,0,-79),(752,1564,6),'Amber',group=group)
    for y in (-704,-335,0,335,704):
        shape((side*817,y,-246),(32,80,451),'Edge',group=group)
        shape((side*810,y,-318),(43,115,43),'Amber',group=group)
    for y in range(-632,633,157):
        shape((x,y,-1),(717,3,3),'Edge',group=group)
    shape((side*1497,0,53),(50,1515,120),'Edge',collision=True,group=group)
    shape((side*1495,0,113),(54,1523,13),'Amber',group=group)
    for y in (-335,335):
        line='Mint' if y>0 else 'Red'
        shape((side*1134,y,1.3),(665,284,2.5),'GreenLane' if y>0 else 'RedLane',group=group)
        for d in (-1,1):
            shape((side*1134,y+d*130,3),(664,15,2),line,group=group)
            for i in range(2):
                shape((side*(999-78*i),y+33*d,4),(25,84,2),'Cream',yaw=d*34,group=group)
            for i in (859,1415):
                post(side*i,y+d*161,24,15,48,'Ink',group)
                post(side*i,y+d*161,51,17,11,line,group)
        if side>0:
            for row in range(2):
                for i in range(8):
                    shape((1192+30*row,y+(i-3.5)*30,3.6),(30,30,2),'Cream' if (row+i)%2==0 else 'Ink',group=group)
        else:
            for i in (-1,1):
                shape((-1240+i*107,y,3),(7,175,2),'Trim',group=group)
    for y in (-631,623):
        shape((x,y,1.6),(612,19,3),'Edge',group=group)
        for k in range(8):
            shape((x-270+k*76,y,4),(51,14,3),'Safety',yaw=22,group=group)


def crate_stack(x, y, n):
    for i in range(n):
        shape((x,y,102+201*i),(410,197,197),'Container',group='Docks')


def storage(x,y):
    # The depot runs along the outside of the quay.
    group='Docks'
    shape((x,y,-140),(1580,2650,284),'Wall',group=group)
    for yy in (-1180,-615,90,740,1175):
        shape((x,yy,2.5),(1520,24,4),'Trim',group=group)
    for yy in (-890,-300,345,955):
        shift=1 if x<0 else -1
        crane=x+shift*510
        shape((crane,yy,10),(326,308,17),'Edge',group=group)
        for side in (-1,1):
            shape((crane+side*143,yy,21),(12,298,5),'Amber',group=group)
    crate_stack(x+430,-912,2)
    crate_stack(x+490,-666,1)
    crate_stack(x-346,-309,1)
    crate_stack(x-366,36,2)
    crate_stack(x-221,742,1)
    for sign0 in (-1,1):
        cx=x+160
        post(cx+sign0*151,241,90,98,225,'Ink',group)
        post(cx+sign0*151,241,109,102,148,'Cream',group)
        post(cx+sign0*151,241,198,101,23,'Apricot',group)
        post(cx+sign0*151,241,220,74,17,'Deck',group)
        post(cx+sign0*151,241,243,14,50,'Ink',group)
    for d in (-1,1):
        shape((x+d*748,0,-138),(64,2704,344),'Ink',group=group)
        shape((x+d*749,0,39),(34,2699,18),'Safety',group=group)


def hoist(x,y):
    group='Crane'
    post(x,y,38,159,76,'Ink',group)
    post(x,y,100,107,91,'Amber',group)
    shape((x,y,349),(90,89,537),'Amber',group=group)
    shape((x+29,y+29,329),(16,36,417),'Apricot',group=group)
    for z in range(201,552,77):
        shape((x,y+51,z),(94,18,12),'Edge',group=group)
    shape((x,y,589),(171,163,111),'Ink',group=group)
    shape((x+64,y+26,622),(157,184,162),'Amber',group=group)
    shape((x+64,y+43,644),(159,165,79),'Glass',group=group)
    shape((x+64,y+30,711),(192,210,26),'Cream',group=group)
    for z in (765,838):
        shape((x+110,y,z),(983,60,28),'Amber',group=group)
    for i in range(9):
        shape((x-329+i*105,y,802),(139,31,21),'Apricot',pitch=(36 if i%2 else -36),group=group)
    shape((x-261,y,791),(201,132,168),'Edge',group=group)
    for offset in (-34,34):
        post(x+523+offset,y,621,5,308,'Rubber',group)
    shape((x+523,y,459),(112,87,60),'Amber',group=group)
    shape((x+523,y,415),(55,43,27),'Ink',group=group)


def buoy(x,y,colour0):
    group='Canal'
    post(x,y,-627,72,56,'Ink',group)
    post(x,y,-595,62,32,colour0,group)
    post(x,y,-542,32,97,'Cream',group)
    post(x,y,-481,13,68,'Edge',group)
    post(x,y,-430,24,47,colour0,group)
    post(x,y,-402,27,9,'Ink',group)

spawn(u.PlayerStart,(-1240.,335.,101.),label='Start_100kg',group='Test')
overview=spawn(u.CameraActor,(0.,2220.,2170.),-44.,-90.,label='Overview',group='Test')
lens=overview.get_component_by_class(u.CameraComponent)
lens.set_field_of_view(65.)
lens.set_editor_property('constrain_aspect_ratio',False)
sun=spawn(u.DirectionalLight,(0.,0.,1200.),-60.,-68.,label='Morning',group='Light')
light=sun.get_component_by_class(u.DirectionalLightComponent)
light.set_mobility(u.ComponentMobility.MOVABLE)
light.set_intensity(3.08)

shape((0,0,-688),(50000,50000,100),'Basin',collision=True,group='Canal')
landing(-1.)
landing(1.)
railing(751)
railing(-751)
storage(-2415,0)
storage(2415,0)
for x in (-2300,-800,800,2300):
    shape((x,-2140,-384),(1500,1910,572),'Edge',group='Harbour')
    shape((x,-2140,-103),(1500,1910,70),'Deck',group='Harbour')
    shape((x,-1175,-110),(1500,35,67),'Safety',group='Harbour')
    for side in (-1,1):
        post(x+side*487,-1160,-404,77,565,'Ink','Harbour')
        post(x+side*487,-1160,-133,82,90,'Apricot','Harbour')
    for lane in (-1720,-1930):
        shape((x,lane,-65),(1500,22,6),'Trim',group='Harbour')
    for j in range(3):
        amount=1+(int(x/800)+j)%2
        for layer in range(amount):
            shape((x-473+469*j,-2300,-66+100+201*layer),(444,194,191),'Container',group='Harbour')
hoist(-1740,-1465)
hoist(925,-1465)
for x in (-668,668):
    buoy(x,1240,'Red')
    buoy(x,-917,'Amber')
for x in (-1230,1230):
    crate_stack(x,948,1)
    crate_stack(x,-945,1)
bridges, crates, meters = [], [], []
for name, y in [('BP_PostBridge',335),('BP_FrailBridge',-335)]:
    cls = assets.load_blueprint_class('/Game/CloudSpanExamples/'+name)
    obj = spawn(cls,(-800.,y,0.),label=name,group='Test')
    require(obj.rebuild_walkway(),'bridge placement')
    bridges.append(obj)
    crate = shape((0.,y-65,48.),(88,88,96),'Box',label='Cargo_'+name,group='Test',dynamic=True)
    crate.set_actor_hidden_in_game(True)
    crates.append(crate)
    meters.append(meter(y,y>0))
post(-875,-613,199,30,23,'Ink','Test')
alarm = post(-875,-613,237,25,62,'Red',group='Test',label='Overload',dynamic=True)
alarm.set_actor_hidden_in_game(True)

require(u.StationGraphLibrary.wire_station(bridges[0],bridges[1],crates[0],crates[1],meters[0],meters[1],alarm,overview),
        'level graph')
actors.set_selected_level_actors([])
require(editor.save_current_level(),'save training station')
u.log('STATION_CREATED_OK')
