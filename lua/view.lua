require "luascape.render"
require "luascape.objects"
require "luascape.graphics"
require "luascape.modules.fx"
require "luascape.logic"

local function callback(file, target)
  local hook = ScriptRenderPass()
  hook.clearFlags = 0
  hook.renderTarget = target
  hook.script = scape.logic.Script.loadFromFile(file)
  return hook
end

return function(level, actor, eye, note)
  local multi = level.levelRenderPass.multiPassRenderer
  local render = Renderer()
  local original = Renderer() -- keep all references owned until deinit
  local camera = Camera()
  local list, byName = {}, {}
  for _,p in pairs(multi.passes) do
    list[#list+1] = p
    byName[p.name] = p
    original.passes:add(p)
  end
  local scene = assert(byName.SceneRenderPass, "Falta a cena 3D")
  local color = assert(byName.VignetteRenderPass, "Falta a passagem final")
  local pre = assert(byName.SeparatePrePass, "Falta o mapa de profundidade")
  local target = assert(scene.renderTarget)
  local side = target.width
  assert(side == target.height, "O alvo de cada olho deve ser quadrado")
  note(string.format("area=%s render=%dx%d",level.name,side,side))
  camera.width, camera.height = side, side
  camera.nearPlane,camera.farPlane = .025,level.camera.farPlane
  render.viewport = Viewport(0,0,side,side)
  local shadow = byName.ShadowMapRenderPass
  local shadowOn = shadow and shadow.enabled
  for _,p in ipairs(list) do
    -- The original orthographic UI and scripted camera are not stereo.
    if p.name == "ScenarioRenderPass" or p.name=="VignetteRenderPass" then break end
    local kind = TypeRegistry.getType(p).name
    if kind=="scape::render::passes::DefaultRenderPass"
      or kind=="scape::render::passes::SkyboxRenderPass"
      or kind=="scape::tinyandbig::renderer::StoneHighlightRenderPass"
      or p.name=="SeparatePrePass" or p.name=="ShadowMapRenderPass" then
      p.camera = camera
    end
    if p.name=="SeparatePrePass" then
      p.nearPlane = camera.nearPlane
      for _,sub in pairs(p.renderer.passes) do
        if sub.name=="DepthNormalPrePass" or sub.name=="depthNormalShadowPrePass" then
          sub.camera = camera
        end
      end
    end
    render.passes:add(p)
  end
  local final = TextureRenderTarget.createColorAndAlphaTextureRenderTarget(side,side)
  color.renderTarget = final
  render.passes:add(callback("tinyvr_tools.lua",target))
  render.passes:add(color)
  render.passes:add(callback("tinyvr_capture.lua",final))
  -- A single native simulation tick, with both eyes rendered from that tick.
  multi.passes:clear()
  local model = {}
  for _,child in pairs(actor.node.children) do model[#model+1]=child end
  return function()
    assert(original)
    for _,child in ipairs(model) do child.hidden=true end
    actor.cameraShakeController.amplitude=0
    for i=0,1 do
      local x,y,z,qx,qy,qz,qw,fov,near = eye(i)
      assert(near,"Sessão OpenXR encerrada")
      camera.translation=Vector(x,y,z)
      camera.rotation=Quaternion(qx,qy,qz,qw)
      camera.fov,camera.nearPlane=fov,near
      -- Share the sun's map, never the per-eye depth or outline passes.
      if shadow then shadow.enabled=shadowOn and i==0 end
      render:render(camera)
    end
    if shadow then shadow.enabled=shadowOn end
  end
end
