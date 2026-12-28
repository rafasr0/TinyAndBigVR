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

return function(level,actor,pointer,hit,note)
  local lastId,stoneName
  local world=level.worldModel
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
        return
      end
    end
  end
  return function()
    update(0)
    update(1)
  end
end
