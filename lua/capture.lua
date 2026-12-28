local capture = assert(package.loadlib("bin64/TinyVRPad.dll","tb_capture"))
function render()
  capture()
end
