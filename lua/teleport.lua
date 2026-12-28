-- Short, ground-to-ground steps. Use the live scene each frame so that
-- cutting a rock or moving a platform invalidates a previously good aim.
return function(level,native,note)
  local aim,landing=native("teleport"),native("landing")
  local up=Vector(0,1,0)
  local down=Vector(0,-1,0)
  local footprint={Vector(0,0,0)}
  for i=0,7 do
    local a=i*math.pi/4
    footprint[i+2]=Vector(.24*math.cos(a),0,.24*math.sin(a))
  end
  local actor
  local function ignoreHit(node)
    for i=1,16 do
      if not node then break end
      -- The original third-person camera and navigation markers can
      -- overlap the spawn point. Keep unrelated invisible barriers solid.
      if node.hidden then
        local name=string.lower(node.name)
        if name:match("camtiny%d*$") or name:match("navpoint%d*$") then return true end
      end
      -- Scape node wrappers do not implement Lua equality.
      if node.name==actor.node.name and
          (node.translationAbsolute-actor.node.translationAbsolute):length()<.001 then return true end
      node=node.parent
    end
    return false
  end

  -- Copy values before another traversal can reuse the hit storage.
  local function cast(a,dir,limit,bothSides)
    local ray=Ray()
    ray.origin,ray.direction=a,dir
    local test=Intersector(ray)
    level.scene:traverseIntersect(test,ray)
    local point,normal
    for _,hit in pairs(test:intersections()) do
      if (hit.frontFacing or bothSides) and hit.distance>.001 and hit.distance<limit
          and not ignoreHit(hit.node) then
        limit=hit.distance
        local p,n=hit.position,hit.normal
        point,normal=Vector(p.x,p.y,p.z),Vector(n.x,n.y,n.z)
      end
    end
    return point,normal
  end

  local function clear(a,b)
    local d=b-a
    local length=d:length()
    return length>.001 and not cast(a,d*(1/length),length,true)
  end

  local function departure(base,p)
    local floor,normal=cast(base+up*.08,down,.85)
    if floor then
      if normal.y>=.78 and base.y-floor.y>=.51 then return floor end
      return nil
    end
    -- The character controller can stand with only the rim of the capsule
    -- on a ledge. Only allow a step IN toward that same patch of ground.
    local horizontal=Vector(p.x-base.x,0,p.z-base.z)
    if horizontal:length()<.65 then return nil end
    local dir=horizontal*(1/horizontal:length())
    local edge=base+dir*.22
    local side=Vector(dir.z,0,-dir.x)
    local y
    for _,offset in ipairs({0,-.07,.07}) do
      local point,surface=cast(edge+side*offset+up*.08,down,.80)
      if not point or surface.y<.85 or math.abs(base.y-point.y-.65)>.05
          or (y and math.abs(point.y-y)>.04) then return nil end
      y=y or point.y
    end
    return Vector(base.x,y,base.z)
  end

  local function walkable(base,p,n)
    if n.y<=.78 or actor:stateIs(Tiny.STATE_DEAD) or actor:stateIs(Tiny.STATE_ROPE)
        or actor:stateIs(Tiny.STATE_CUT) or actor:stateIs(Tiny.STATE_ROCKET)
        or actor:stateIs(Tiny.STATE_CUTSCENE) then return false end
    local floor=departure(base,p)
    if not floor then return false end
    local diff=p-floor
    local dist=math.sqrt(diff.x*diff.x+diff.z*diff.z)
    if dist<.65 or dist>5.25 or diff.y>.42 or diff.y<-.65 then return false end

    -- Check the swept path at the feet, torso and head, including the
    -- sides of the capsule. The visible arc alone could clear a low wall.
    local across=Vector(diff.z/dist,0,-diff.x/dist)
    for _,height in ipairs({.23,.69,1.17,1.30}) do
      for _,offset in ipairs({0,-.23,.23}) do
        -- The capsule narrows near the feet. Allow shallow rubble at
        -- either side, while still testing the center at step height.
        local h=offset==0 and height or math.max(.30,height)
        local delta=up*h+across*offset
        if not clear(floor+delta,p+delta) then return false end
      end
    end
    -- Cast down through headroom to catch low ceilings in the middle of
    -- the path as well as gaps and abrupt changes in floor height.
    local count=math.ceil(dist/.38)
    local last=floor.y
    for j=1,count-1 do
      local q=floor+diff*(j/count)
      local foot,surface=cast(q+up*1.43,down,1.76,true)
      if not foot or surface.y<.72 or math.abs(foot.y-q.y)>.33
          or math.abs(foot.y-last)>.25 then return false end
      last=foot.y
    end
    if math.abs(p.y-last)>.25 then return false end
    -- Require overhead clearance and support around the landing point.
    for _,offset in ipairs(footprint) do
      local foot,surface=cast(p+offset+up*1.43,down,1.60,true)
      if not foot or surface.y<.78 or math.abs(foot.y-p.y)>.15 then return false end
    end
    return true
  end

  local function project(start,u,v,w)
    local flat=math.sqrt(u*u+w*w)
    local direction=Vector(u,0,w)*(1/math.max(.05,flat))
    local rise=1.1+6*math.max(-1.5,math.min(.7,v/math.max(.05,flat)))
    local function arc(t)
      return start+direction*(6*t)+up*((rise-8*t)*t)
    end
    local previous,goal,normal,stop=start,nil,up,1
    for j=1,12 do
      local nextPoint=arc(j/12)
      local delta=nextPoint-previous
      local length=delta:length()
      if length>.0001 then
        local p,n=cast(previous,delta*(1/length),length+.0001)
        if p then
          goal,normal=p,n
          stop=(j-1+(p-previous):length()/length)/12
          break
        end
      end
      previous=nextPoint
    end
    local cc=actor.characterController
    local valid=goal and flat>.15 and walkable(cc.position,goal,normal)
    return goal or previous,arc(stop*.5),normal,valid,cc
  end

  local reported=false
  return function(current)
    local x,y,z,u,v,w=aim()
    if not x then return false end
    actor=current
    local start=Vector(x,y,z)
    local ok,goal,mid,normal,valid,cc=pcall(project,start,u,v,w)
    if not ok then
      -- A destroyed mesh must invalidate the old target, even if the
      -- controller is already confirming it. Retry on the next frame.
      if not reported then note("teleport trace failed "..tostring(goal)) end
      reported=true
      local d=Vector(u,v,w)
      goal,mid,normal,valid=start+d*.45,start+d*.225,up,false
    end
    local accepted=landing(x,y,z,goal.x,goal.y,goal.z,mid.x,mid.y,mid.z,
                           normal.x,normal.y,normal.z,valid and 1 or 0)
    if accepted==true and valid then
      cc:warp(goal+up*.66)
      note("teleport landed")
    end
    return true
  end
end
