-- Observe the engine once per pair. Two explicit lab fixtures accelerate
-- movie time. Only the requested group fires its stock exit events.
local exits={
  ["01tutorial"]="tutbig02",["01bcliff"]="l01bend",
  ["02bridge"]="l02_cut04_big2",["04pyramid"]="l04_end03",
  ["05inside"]="l05_enable03",["06endfight"]="l06_end02",
  retro02="retro02end",retro03="retro03end",retro04="retro04end",
  retro05="retro06end",retro07="retro07end",retro08="retro08end",
  retro09="retro09end"
}
return function(note, stats)
  local prev=""
  local test=os.getenv("TINYVR_LAB")=="1" and os.getenv("TINYVR_TIMELINE_TEST")
  local steps,tripped,originalSpeed=0,false,nil
  local bag,arena=false,false
  local story=os.getenv("TINYVR_STORY")=="1"
  return function(level,actor)
    local i,pairsDone=stats()
    if level.name=="01tutorial" and os.getenv("TINYVR_SCENE")=="lesson" then
      local present=level.worldModel:getEntityByName("rucksack")~=nil
      if present~=bag then
        bag=present
        note("backpack "..(bag and "available" or "collected").." frame="..i)
      end
    end
    if test and level.timeFactor>0 then
      local retro=level.name:sub(1,5)=="retro"
      local group=(test=="retro" and retro) or (test=="ending" and not retro)
      if actor:stateIs(Tiny.STATE_CUTSCENE) then
        originalSpeed=originalSpeed or level.timeFactor
        -- Keep real physics time for falling rocks and both arena scenes.
        local physical=(level.name=="01bcliff" and tripped) or (level.name=="06endfight" and story)
        level.timeFactor=physical and originalSpeed or 5
      elseif not actor:stateIs(Tiny.STATE_DEAD) then
        if originalSpeed then level.timeFactor=originalSpeed;originalSpeed=nil end
        steps=steps+1
        if group and exits[level.name] and not tripped and steps>=42 then
          local name=exits[level.name]
          tripped=true
          if level.name=="06endfight" and not arena then
            -- Enter the second arena with the earlier one-shot consumed.
            -- In story mode also play that event before the final one.
            local model=level.worldModel
            local trigger=model:getEntityByName("dialogue_012")
            if trigger then model.entities:remove(trigger) end
            if story then
              arena,steps,tripped=true,0,false
              name="l06_end01"
            end
          end
          note("Testing end "..name.." frame="..i)
          level.scenario:playCutscene(name)
        end
      end
    end
    local state=""
    for _,s in ipairs({"AIM","CUT","ROPE","ROCKET","DEAD","CUTSCENE"}) do
      if actor:stateIs(Tiny["STATE_"..s]) then state=state..s end
    end
    if state=="" then state="idle" end
    if state~=prev or i==1 or i%20==0 then
      local count=0
      local stones={}
      local p=actor.node.translationAbsolute
      for _,e in pairs(level.worldModel.entities) do
        if e.identifier==Crystal.IDENTIFIER then
          count=count+1
          if string.find(e.name,"Ref_cliffBrocken011:brockenCliff01",1,true) then
            local a,b=Vector(),Vector()
            e.node:getBoundingBox(a,b)
            local pos=(a+b)*.5
            stones[#stones+1]=string.format("%d:%.3f,%.3f,%.3f",e.id,pos.x,pos.y,pos.z)
          end
        end
      end
      table.sort(stones)
      note(string.format("frame=%d stereo=%d state=%s count=%d pos=%.3f,%.3f,%.3f rock=%s",
        i,pairsDone,state,count,p.x,p.y,p.z,table.concat(stones,"/")))
      prev=state
    end
  end
end
