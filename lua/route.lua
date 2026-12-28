-- Called by the original timeline, after the end-of-stage actions.
-- Defer teardown until both OpenXR views of the current frame are done.
function onExecute(target)
  assert(package.loadlib("bin64/TinyVRPad.dll","tb_route"))(tonumber(target))
end
