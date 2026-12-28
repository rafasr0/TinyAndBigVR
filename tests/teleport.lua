-- Test the production trajectory and landing queries without a game or a headset.
local implementation=dofile(arg[1])
local V={}
V.__index=V
function Vector(x,y,z) return setmetatable({x=x,y=y,z=z},V) end
function V.__add(a,b) return Vector(a.x+b.x,a.y+b.y,a.z+b.z) end
function V.__sub(a,b) return Vector(a.x-b.x,a.y-b.y,a.z-b.z) end
function V.__mul(a,n) return Vector(a.x*n,a.y*n,a.z*n) end
function V:length() return math.sqrt(self.x*self.x+self.y*self.y+self.z*self.z) end
function Ray() return {} end
function Intersector() return {hits={},intersections=function(t) return t.hits end} end

Tiny={STATE_DEAD=1,STATE_ROPE=2,STATE_CUT=3,STATE_ROCKET=4,STATE_CUTSCENE=5}
local up=Vector(0,1,0)
local zero=Vector(0,0,0)
local wall=Vector(0,0,-1)
local world={name="map",translationAbsolute=zero}
local level={scene={}}
local cc={position=up*.66}
local actor={characterController=cc,node={name="actor",translationAbsolute=cc.position}}
local case,valid,moved,queries
function cc:warp(where) moved=where end
function actor:stateIs(state) return case.state==state end

function level.scene:traverseIntersect(test,ray)
  queries=queries+1
  if case.stale then error("stale scene node") end
  local function plane(axis,value,normal,condition,node)
    local d=ray.direction[axis]
    if math.abs(d)<1e-6 then return end
    local t=(value-ray.origin[axis])/d
    local p=ray.origin+ray.direction*t
    if t>0 and (not condition or condition(p)) then
      local facing=normal[axis]*d<0
      table.insert(test.hits,{position=p,distance=t,normal=normal,frontFacing=facing,node=node or world})
    end
  end
  if case.obstacle then
    plane("z",1.2,wall,case.obstacle)
  end
  if case.self then plane("z",.12,wall,nil,{name="jacket",parent=actor.node}) end
  if case.helper then plane("z",1.1,wall,nil,{name=case.helper,hidden=case.hidden}) end
  if case.roof then plane("y",1.25,up*(-1),case.roof) end
  if not case.void then plane("y",0,case.normal or up,case.floor) end
end

local callbacks={}
function callbacks.teleport()
  if case.inactive then return end
  return 0,.86,case.reach or 0,0,case.pitch or 0,1
end
function callbacks.landing(x,y,z,gx,gy,gz,mx,my,mz,nx,ny,nz,allowed)
  valid=allowed==1
  return valid and not case.preview
end
local trace=implementation(level,function(k) return assert(callbacks[k]) end,function() end)
local total=0
local function check(name,options,expected)
  case,valid,moved,queries=options,nil,nil,0
  cc.position=up*(options.altitude or .66)
  local aiming=trace(actor)
  if options.inactive then
    assert(not aiming and not moved and queries==0,name)
  else
    assert(aiming and valid==expected and queries>0,name)
    if expected and not options.preview then
      assert(moved and moved.z>2 and moved.z<3 and math.abs(moved.y-.66)<.001,name)
    else
      assert(not moved,name)
    end
  end
  total=total+1
end

check("inactive",{inactive=true})
check("invalidated scene",{stale=true},false)
check("clear",{preview=true},true)
check("supported",{},true)
check("own mesh",{self=true},true)
check("hidden camera proxy",{helper="camtiny2",hidden=true},true)
check("hidden camera proxy in pyramid",{helper="pasted__camtiny",hidden=true},true)
check("hidden navigation helper",{helper="navPoint02",hidden=true},true)
check("hidden wall",{helper="wall",hidden=true},false)
check("visible wall",{helper="camtiny",hidden=false},false)
check("void",{void=true},false)
check("too far",{pitch=.7,reach=.8},false)
check("steep",{normal=Vector(.8,.6,0)},false)
check("airborne",{altitude=1.2},false)
check("gap",{floor=function(p) return p.z<.8 or p.z>1.6 end},false)
check("edge",{floor=function(p) return p.x<.16 end},false)
check("inward from supported rim",{floor=function(p) return p.z>.16 end},true)
check("inward past unsupported rim",{floor=function(p) return p.z>.24 end},false)
check("no landing from one point of support",{floor=function(p) return p.z>.31 or
  (p.z>.16 and math.abs(p.x)<.02) end},false)
check("airborne near rim",{altitude=.76,floor=function(p) return p.z>.16 end},false)
check("pebble at foot",{obstacle=function(p) return p.x>.18 and p.y<.25 end},true)
check("low wall",{obstacle=function(p) return p.y<.48 end},false)
check("wall at shoulder",{obstacle=function(p) return p.x>.15 end},false)
check("low roof",{roof=function(p) return p.z>2 end},false)
check("mid-route ceiling",{roof=function(p) return p.z>.6 and p.z<1.5 end},false)
check("diagonal edge",{floor=function(p) return p.z+p.x<2.68 end},false)
check("overhead beam",{obstacle=function(p) return p.y>1.20 and p.y<1.40 end},false)
for _,state in pairs(Tiny) do check("busy "..state,{state=state},false) end
print("PASS "..total.." teleport trajectory and clearance checks")
