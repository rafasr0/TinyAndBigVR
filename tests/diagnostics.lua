-- Observe the engine after each stereo pair. Do not edit the simulation.
return function(note, stats)
  local prev=""
  return function(level,actor)
    local i,pairsDone=stats()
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
