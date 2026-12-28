-- Schedule an accessible caption at the same point as the native bubble.
-- The player's installed script supplies the words and the delivery time.
return function(who,words,_,duration,manual,readTime)
  require "utility.scenarios"
  local buttons={
    jump="A",move="left stick",use_laser="right trigger",use_rope="left trigger",
    use_rocket="B",restart="both sticks",radio_skip="Y > Ajustes",
    radio_play_stop="Y > Ajustes",inventory="Y"
  }
  words=tostring(words):gsub("<([%w_]+)>",buttons)
  words=words:gsub("%*+%[textures%.bubbleimages%.([%w_]+)%]%*+","%1")
  words=words:gsub("#blue ",""):gsub("[#%*]",""):gsub("%s+"," ")
  words=words:gsub("^%s+",""):gsub("%s+$","")
  if #words>0 then
    createScriptAction("behaviors.tinyvr_talk",false,who,words,
      math.max(2.25,tonumber(readTime) or tonumber(duration) or 3),manual and 1 or 0)
  end
end
