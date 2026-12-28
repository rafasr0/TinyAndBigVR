function onExecute(who,words,duration,manual)
  assert(package.loadlib("bin64/TinyVRPad.dll","tb_talk"))(
    tostring(who),tostring(words),tonumber(duration),tonumber(manual))
end
