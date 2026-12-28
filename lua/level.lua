-- Loaded inside the isolated area, after the stock level script.
local function native(name)
  return assert(package.loadlib("bin64/TinyVRPad.dll", "tb_" .. name))
end
local start, begin, stop = native("start"), native("begin"), native("stop")
local note, aim, finish = native("note"), native("aim"), native("finish")
local entry, leave = native("entry"), native("leave")
local before, after = initLevel, postInitWorldModel
local originalUpdate = rawget(_G,"updateLevel")
local originalClose = rawget(_G,"deinitLevel")
local catalog = dofile("tinyvr/catalog.lua")
local view, closed, diagnose, trace, speed, moving, index

function initLevel(level)
  before(level)
  level.statisticsVisible = false
end

function postInitWorldModel(level)
  if after then after(level) end
  local actor = level.worldModel:getTiny()
  actor.playerProgress.cheated = true
  for i,area in ipairs(catalog) do
    if area[1]==level.name then index=i end
  end
  assert(index,"Fase fora do catálogo VR")
  start(index,catalog[index][5])
  for _,area in ipairs(catalog) do entry(unpack(area)) end
  if os.getenv("TINYVR_DIAGNOSTICS") == "1" then
    diagnose = dofile("tinyvr/diagnostics.lua")(note,native("stats"))
  end
end

local function shutdown()
  if not closed then
    closed = true
    stop()
  end
end

local function change(level,id)
  local area=assert(catalog[id],"Destino desconhecido")
  local manager=StageManager.instance()
  local collection=assert(manager:getStageByName("retro"))
  local nextStage
  if area[6]==2 then
    collection.nextLevel=area[1]
    nextStage=collection
  else
    nextStage=assert(manager:getStageByName(area[1]))
  end
  note("change "..level.name.." -> "..area[1])
  moving=true
  leave()
  -- The active retro puzzle and its parent both own scene resources.
  -- Deactivate the child first, including on a retry of the same puzzle.
  manager:deactivateStage(level)
  if catalog[index][6]==2 then manager:deactivateStage(collection) end
  manager:activateStage(nextStage)
end

local function playView(level,actor)
  local x,y,z,u,v,w = aim()
  if x and w then
    local p = Vector(x,y,z)
    local camera=level.camera
    camera.translation = p
    local up = math.abs(v) > .9999 and Vector.AXIS_Z or Vector.AXIS_Y
    camera:lookAt(p + Vector(u,v,w), up)
  end
  local shown={}
  for _,child in pairs(actor.node.children) do
    if not child.hidden then
      shown[#shown+1]=child
      child.hidden=true
    end
  end
  actor.cameraShakeController.amplitude=0
  local restore=trace(actor)
  view(false)
  if restore then restore() end
  for _,child in ipairs(shown) do child.hidden=false end
end

local arriving=true
local function frame(level)
  -- Restoring a checkpoint replaces the player, even if its ID is reused.
  local actor=level.worldModel:getTiny()
  if not actor then return end
  if not actor.playerProgress.cheated then actor.playerProgress.cheated=true end
  if not view then
    view = dofile("tinyvr/view.lua")(level, native("eye"), note, native("credit"))
    trace = dofile("tinyvr/pointers.lua")(level,native,note)
  end
  local body = actor.node.translationAbsolute
  local camera = level.camera
  local dir = camera.direction
  local filming=actor:stateIs(Tiny.STATE_CUTSCENE)
  -- The interior starts facing its outer wall after the opening warp.
  -- Set the initial VR heading toward the hall. Do not rotate the player.
  if arriving and not filming then
    if level.name=="05inside" then
      dir=Vector(-body.x,0,-body.z)
    elseif level.name=="01tutorial" then
      local bag=level.worldModel:getEntityByName("rucksack")
      if bag and bag.node then
        local goal=bag.node.translationAbsolute-body
        dir=Vector(goal.x,0,goal.z)
      end
    end
  end
  local status,paused,movie,target = begin(body.x,body.y,body.z,dir.x,dir.y,dir.z,camera.farPlane,
                       actor:stateIs(Tiny.STATE_ROCKET) and 1 or 0,
                       actor:stateIs(Tiny.STATE_CUT) and 1 or 0,
                       filming and 1 or 0)
  if status < 0 then
    shutdown()
    os.exit(status == -1 and 0 or 21)
  end
  if status == 0 then return end
  if movie==0 and paused==0 then arriving=false end
  -- Only stop the level clock. The compositor and tracked input keep running.
  if paused==1 and not speed then
    speed=level.timeFactor
    level.timeFactor=0
    note("pause "..level.name)
  elseif paused==0 and speed then
    level.timeFactor=speed
    speed=nil
    note("resume "..level.name)
  end
  if movie==1 then view(true) else playView(level,actor) end
  assert(finish()==1,"Falha ao entregar as duas vistas.")
  if diagnose then diagnose(level,actor) end
  if target~=0 then
    if speed then level.timeFactor=speed end
    change(level,target)
  end
end

function updateLevel(level)
  if closed or moving then return end
  if originalUpdate and not speed then originalUpdate(level) end
  local ok, errorText = pcall(frame,level)
  if not ok then
    note("ERROR "..tostring(errorText))
    shutdown()
    os.exit(20)
  end
end

function deinitLevel(level)
  if not moving then shutdown() end
  if originalClose then originalClose(level) end
end
