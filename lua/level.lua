-- Loaded inside the isolated area, after the stock level script.
local function native(name)
  return assert(package.loadlib("bin64/TinyVRPad.dll", "tb_" .. name))
end
local start, begin, stop = native("start"), native("begin"), native("stop")
local note, aim, finish = native("note"), native("aim"), native("finish")
local before, after = initLevel, postInitWorldModel
local originalUpdate = rawget(_G,"updateLevel")
local originalClose = rawget(_G,"deinitLevel")
local view, closed, diagnose, trace

function initLevel(level)
  before(level)
  -- The lab has no keyboard. Input begins only after postInitWorldModel.
  settings.game.loadingscreen.pressakey = false
end

function postInitWorldModel(level)
  if after then after(level) end
  local actor = level.worldModel:getTiny()
  -- Use the engine's practice mode to keep this area out of highscores.
  actor.playerProgress.cheated = true
  start()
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

local function frame(level)
  -- Restoring a checkpoint replaces the player, even if its ID is reused.
  local actor=level.worldModel:getTiny()
  if not actor then return end
  if not actor.playerProgress.cheated then actor.playerProgress.cheated=true end
  if not view then
    view = dofile("tinyvr/view.lua")(level, native("eye"), note)
    trace = dofile("tinyvr/pointers.lua")(level,native,note)
  end
  local body = actor.node.translationAbsolute
  local camera = level.camera
  local dir = camera.direction
  local status = begin(body.x,body.y,body.z,dir.x,dir.y,dir.z,camera.farPlane,
                       actor:stateIs(Tiny.STATE_ROCKET) and 1 or 0,
                       actor:stateIs(Tiny.STATE_CUT) and 1 or 0)
  if status < 0 then
    shutdown()
    os.exit(status == -1 and 0 or 21)
  end
  if status == 0 then return end
  local x,y,z,u,v,w = aim()
  if x and w then
    -- Only the gameplay camera picks a target. The two view cameras are
    -- independent and are never fed back into the aiming state machine.
    local p = Vector(x,y,z)
    camera.translation = p
    local up = math.abs(v) > .9999 and Vector.AXIS_Z or Vector.AXIS_Y
    camera:lookAt(p + Vector(u,v,w), up)
  end
  for _,child in pairs(actor.node.children) do child.hidden=true end
  actor.cameraShakeController.amplitude=0
  local restore=trace(actor)
  view()
  if restore then restore() end
  assert(finish()==1,"Falha ao entregar as duas vistas.")
  if diagnose then diagnose(level,actor) end
end

function updateLevel(level)
  if closed then return end
  if originalUpdate then originalUpdate(level) end
  local ok, errorText = pcall(frame,level)
  if not ok then
    note("ERROR "..tostring(errorText))
    shutdown()
    os.exit(20)
  end
end

function deinitLevel(level)
  shutdown()
  if originalClose then originalClose(level) end
end
