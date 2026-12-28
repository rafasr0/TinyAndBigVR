local draw = assert(package.loadlib("bin64/TinyVRPad.dll","tb_draw"))
function render()
  draw()
end
