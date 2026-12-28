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

return function(level, eye, note, credit)
  local multi = level.levelRenderPass.multiPassRenderer
  local render, film, screen = Renderer(),Renderer(),Renderer()
  local original = Renderer() -- keep all references owned until deinit
  local camera = Camera()
  local list, byName, cameras = {}, {}, {}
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
  for _,renderer in ipairs({render,film,screen}) do renderer.viewport=Viewport(0,0,side,side) end
  local shadow = byName.ShadowMapRenderPass
  local shadowOn = shadow and shadow.enabled
  local final = TextureRenderTarget.createColorAndAlphaTextureRenderTarget(side,side)
  local play=true
  for _,p in ipairs(list) do
    if p.name=="ScenarioRenderPass" or p.name=="VignetteRenderPass" then play=false end
    if play then
      local kind = TypeRegistry.getType(p).name
      if kind=="scape::render::passes::DefaultRenderPass"
        or kind=="scape::render::passes::SkyboxRenderPass"
        or kind=="scape::tinyandbig::renderer::StoneHighlightRenderPass"
        or p.name=="SeparatePrePass" or p.name=="ShadowMapRenderPass" then
        cameras[#cameras+1]=p
      end
      if p.name=="SeparatePrePass" then
        for _,sub in pairs(p.renderer.passes) do
          if sub.name=="DepthNormalPrePass" or sub.name=="depthNormalShadowPrePass" then
            cameras[#cameras+1]=sub
          end
        end
      end
      render.passes:add(p)
    elseif p.name~="ScenarioRenderPass" then
      p.renderTarget=final
    end
    film.passes:add(p)
    if p.name=="FadeRenderPass" then break end
  end
  render.passes:add(callback("tinyvr_tools.lua",target))
  render.passes:add(color)
  render.passes:add(callback("tinyvr_capture.lua",final))
  -- A scripted camera moves only inside this one cinema image. Include
  -- dialogue, titles and credits, then put that image on the same physical
  -- screen for both eyes. Never execute a scripted scene twice per tick.
  -- The stock credits are composited after the level. Reference their
  -- textures through the game's provider before taking the movie frame.
  local page,quad=0
  if level.name=="07outro" then
    quad=QuadRenderPass()
    quad.clearFlags=0
    quad.renderTarget=final
    quad.material.alphaBlendState=graphics.createAlphaBlendState(
      AlphaBlendState.BLEND_SRC_ALPHA, AlphaBlendState.BLEND_INV_SRC_ALPHA)
    quad.enabled=false
    film.passes:add(quad)
  end
  film.passes:add(callback("tinyvr_film.lua",final))
  screen.passes:add(callback("tinyvr_capture.lua",final))
  multi.passes:clear()
  local lastMode
  return function(movie)
    assert(original)
    if movie~=lastMode then
      local use=movie and level.camera or camera
      for _,pass in ipairs(cameras) do pass.camera=use end
      pre.nearPlane=use.nearPlane
      lastMode=movie
    end
    if quad then
      local index=credit()
      if index~=page then
        page=index
        quad.enabled=page>0
        if page>0 then
          local key=string.format("textures.credits.page%02d",page)
          local texture=ResourceManager.instance():getResource(key)
          note("credits "..page.." "..texture.width.."x"..texture.height)
          quad.material:getOrCreateTextureState():setTexture(0,texture)
        end
      end
    end
    if movie then film:render(level.camera) end
    for i=0,1 do
      local x,y,z,qx,qy,qz,qw,fov,near = eye(i)
      assert(near,"Sessão OpenXR encerrada")
      camera.translation=Vector(x,y,z)
      camera.rotation=Quaternion(qx,qy,qz,qw)
      camera.fov,camera.nearPlane=fov,near
      if movie then
        screen:render(camera)
      else
        -- Share the sun's map, never the per-eye depth or outline passes.
        if shadow then shadow.enabled=shadowOn and i==0 end
        render:render(camera)
      end
    end
    if shadow then shadow.enabled=shadowOn end
  end
end
