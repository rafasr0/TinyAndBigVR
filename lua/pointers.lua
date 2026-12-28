-- Resolve both rays against the live scene, including freshly cut pieces.
reflect.makeNamespaceGlobal("scape::scene")
reflect.makeNamespaceGlobal("scape::math")

-- Additional input for the existing rope. A deliberate physical pull
-- reels in a movable stone. It never translates the player or the camera.
local function reel(stone,contact,hand,pull)
  if pull<=0 or stone.identifier~=Crystal.IDENTIFIER then return end
  local body=stone.body
  if not body or not body.enabled then return end
  local mass=body.mass
  if mass<=0 or mass>tonumber(settings.tiny.rope.maxMass) then return end
  local delta=hand-contact
  local distance=delta:length()
  if distance<1.5 then return end
  local dir=delta*(1/distance)
  local velocity=body.linearVelocity
  local closing=dir.x*velocity.x+dir.y*velocity.y+dir.z*velocity.z
  local desired=math.min(4.35*pull,2*(distance-1.5))
  local limit=math.min(80,tonumber(settings.tiny.rope.forcePerMass))
  local accel=math.min(limit,math.max(0,(desired-closing)*25))
  if accel>0 then body:addForce(dir*(accel*mass)) end
end

return function(level,native,note)
  local teleport=dofile("tinyvr/teleport.lua")(level,native,note)
  local actor,world
  local pointer,hit=native("pointer"),native("hit")
  local guide,sample=native("guide"),native("sample")
  -- A single normal from a smoothed mesh can send a long straight preview
  -- inside the object. Intersect short sections with the real surface.
  local function cutPreview(first,origin,forward)
    local a,b,c,steps=guide()
    if not steps then return end
    local offset=Vector(a,b,c)
    -- A subsequent traversal can reuse the storage backing the previous
    -- intersection. Snapshot the name and distance before tracing again.
    local name,distance=first.node.name,first.distance
    local center=first.position
    sample(0,center.x,center.y,center.z)
    local function segment(k)
      local ray=Ray()
      local d=forward+offset*k
      ray.origin,ray.direction=origin,d*(1/d:length())
      local sweep=Intersector(ray)
      level.scene:traverseIntersect(sweep,ray)
      for _,h in pairs(sweep:intersections()) do
        if h.frontFacing and h.distance>.16 then
          if h.node.name~=name or math.abs(h.distance-distance)>distance*.30 then return false end
          local p=h.position
          sample(k,p.x,p.y,p.z)
          return true
        end
      end
      return false
    end
    for k=1,steps do if not segment(k) then break end end
    for k=1,steps do if not segment(-k) then break end end
  end
  local muzzle=native("muzzle")
  -- The stock effect has one axial cylinder, four rings and the emitter.
  -- Relocate the effect just for the eye passes. Keep the game's moving
  -- point of impact, particle simulation and cut plane intact.
  local function alignLaser()
    local x,y,z=muzzle()
    local base=actor.node.translationAbsolute
    for _,node in pairs(level.particleScene.children) do
      if #node.children==6 and (node.translationAbsolute-base):length()<2 then
        local rings=0
        for _,part in pairs(node.children) do
          if part.visual and TypeRegistry.getType(part.visual).name=="scape::visuals::Torus" then
            rings=rings+1
          end
        end
        if rings==4 then
          if not z then
            local wasHidden=node.hidden
            node.hidden=true
            return function() node.hidden=wasHidden end
          end
          local oldPos,oldRot=node.translation,node.rotation
          local p=Vector(oldPos.x,oldPos.y,oldPos.z)
          local q=Quaternion(oldRot.x,oldRot.y,oldRot.z,oldRot.w)
          local ray=Ray()
          ray.origin=p
          ray.direction=q:rotate(Vector.AXIS_Z)
          local sweep=Intersector(ray)
          level.scene:traverseIntersect(sweep,ray)
          local at=p+ray.direction*actor.range
          for _,h in pairs(sweep:intersections()) do
            if h.frontFacing and h.distance>.18 then
              at=Vector(h.position.x,h.position.y,h.position.z)
              break
            end
          end
          local tip=Vector(x,y,z)
          local aim=at-tip
          if aim:length()<.001 then return end
          node.translation=tip
          node.rotation=Quaternion.quaternionFromVectors(Vector.AXIS_Z,aim*(1/aim:length()))
          return function()
            node.translation=p
            node.rotation=q
          end
        end
      end
    end
  end
  local lastId,stoneName
  local function attachment(hand,pull)
    local rope=world:getEntityByName("rope")
    if not rope or rope.connects1~=actor.id then return end
    -- References can expire after a cut. Remember the name, check the ID
    -- again each frame and never keep a stale reference to the body.
    local stone=stoneName and world:getEntityByName(stoneName)
    if not stone or stone.id~=rope.connects2 then
      stone,stoneName=nil,nil
      for _,e in pairs(world.entities) do
        if e.id==rope.connects2 then stone,stoneName=e,e.name break end
      end
    end
    if not stone or not stone.node then return end
    local node=stone.node
    local contact=node.translationAbsolute+node.rotationAbsolute:rotate(rope.localOrigin2)
    if lastId~=rope.id then
      note(string.format("rope=%d target=%d contact=%.3f,%.3f,%.3f",
                         rope.id,stone.id,contact.x,contact.y,contact.z))
      lastId=rope.id
    end
    rope.node.hidden=true
    reel(stone,contact,hand,pull)
    return contact
  end
  local function update(i)
    local x,y,z,u,v,w,mode,pull=pointer(i)
    if not mode then return end
    if i==0 and actor:stateIs(Tiny.STATE_ROPE) then
      local hooked=attachment(Vector(x,y,z),pull)
      if hooked then
        hit(0,hooked.x,hooked.y,hooked.z,0,1,0,1)
        return
      end
    end
    local ray=Ray()
    ray.origin,ray.direction=Vector(x,y,z),Vector(u,v,w)
    local tester=Intersector(ray)
    level.scene:traverseIntersect(tester,ray)
    -- The intersector owns the hit list. Copy numbers immediately.
    for _,r in pairs(tester:intersections()) do
      if r.frontFacing and r.distance>.16 and r.distance<actor.range then
        local p,n=r.position,r.normal
        hit(i,p.x,p.y,p.z,n.x,n.y,n.z,0)
        if i==1 and mode==1 then cutPreview(r,ray.origin,ray.direction) end
        return
      end
    end
  end
  return function(current)
    actor,world=current,level.worldModel
    if teleport(actor) then return end
    if actor:stateIs(Tiny.STATE_CUT) then return alignLaser() end
    update(0)
    update(1)
  end
end
