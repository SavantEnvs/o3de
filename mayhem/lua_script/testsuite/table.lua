local t = {}
for i = 1, 20 do t[i] = tostring(i) .. string.rep("x", i) end
local s = table.concat(t, ",")
local c = Color(0.1, 0.2, 0.3, 1.0)
local aabb = Aabb.CreateFromMinMax(Vector3(0,0,0), Vector3(1,1,1))
local inside = aabb:Contains(Vector3(0.5, 0.5, 0.5))
