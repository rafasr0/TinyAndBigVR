local level=StageManager.instance():getActiveLevel()
local sc=level.scenario
sc:startBright()
sc:showEntity("titleObject",false)
sc:tinyGlasses(true,true)
sc:setTinyCameraRotation(0)
sc:slipBackFromCamera(0)
