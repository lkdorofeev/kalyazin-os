-- Mineclonia ARMv5, modified 2026-12-18.
-- SPDX-License-Identifier: GPL-3.0-or-later
-- Build-time Luanti mod. Runs in a private world with the full game installed.
-- Deliberately exports data, never evaluates untrusted node metadata as code.
local dir = core.get_worldpath() .. "/smart-"
local function write(f, t)
    local s = core.write_json(t)
    assert(s)
    f:write(s, "\n")
end
local function finish()
    core.log("action","SMARTBOOK export complete")
    core.request_shutdown("Saved offline world",false,0)
end
-- Loop over 16-node slabs so that even a deep map doesn't need a huge Lua table.
local function capture(p1,p2)
    local names,chars={},{}
    local directions=assert(io.open(dir .. "facing.tsv","wb"))
    local oriented={}
    local f=assert(io.open(dir .. "map.bin","wb"))
    for y=p1.y,p2.y,16 do
        local y2=math.min(y+15,p2.y)
        local vm=core.get_voxel_manip()
        local lo,hi=vm:read_from_map({x=p1.x,y=y,z=p1.z},{x=p2.x,y=y2,z=p2.z})
        local area=VoxelArea:new{MinEdge=lo,MaxEdge=hi}
        local data=vm:get_data()
        local turns=vm:get_param2_data()
        for iy=y,y2 do
            local rows={}
            for z=p1.z,p2.z do
                local i=area:index(p1.x,iy,z)
                local row={}
                for dx=0,p2.x-p1.x do
                    local k=data[i+dx]
                    if not k then error("voxel bounds "..core.pos_to_string(lo).." "..core.pos_to_string(hi).." i="..i.." step="..dx.." total="..#data.." y="..iy.." z="..z) end
                    if not chars[k] then
                        chars[k]=string.char(k%256,math.floor(k/256))
                        local name=core.get_name_from_content_id(k)
                        names[tostring(k)]=name
                        local def=core.registered_nodes[name]
                        oriented[k]=def and (def.paramtype2=="facedir" or def.paramtype2=="4dir" or def.paramtype2=="wallmounted" or def.paramtype2=="colorfacedir" or def.paramtype2=="colorwallmounted")
                    end
                    if oriented[k] and turns[i+dx] ~= 0 then
                        local idx=((iy-p1.y)*(p2.z-p1.z+1)+z-p1.z)*(p2.x-p1.x+1)+dx
                        directions:write(idx,"\t",names[tostring(k)],"\t",turns[i+dx],"\n")
                    end
                    row[#row+1]=chars[k]
                end
                rows[#rows+1]=table.concat(row)
            end
            f:write(table.concat(rows))
        end
    end
    f:close()
    directions:close()
    local m=assert(io.open(dir .. "map.json","wb"))
    write(m,{p1=p1,p2=p2,names=names,seed=core.get_mapgen_setting("seed"),mapgen=core.get_mapgen_setting("mg_name")})
    m:close()
    finish()
end
core.register_on_mods_loaded(function()
    core.after(0,function()
        local x=tonumber(core.settings:get("smart_x")) or 0
        local z=tonumber(core.settings:get("smart_z")) or 0
        local p1={x=x-96,y=-128,z=z-96}
        local p2={x=x+95,y=79,z=z+95}
        local realm=core.settings:get("smart_realm")
        if realm=="nether" then
            p1.y=mcl_vars.mg_nether_min
            p2.y=p1.y+127
        elseif realm=="end" then
            p1.y=mcl_vars.mg_end_min
            p2.y=p1.y+111
        end
        local function section(y,tries)
            if y>p2.y then capture(p1,p2) return end
            local errors=0
            local a,b={x=p1.x,y=y,z=p1.z},{x=p2.x,y=math.min(y+31,p2.y),z=p2.z}
            core.emerge_area(a,b,function(_,action,n)
                if action == core.EMERGE_ERRORED or action == core.EMERGE_CANCELLED then errors=errors+1 end
                if n==0 then
                    core.after(0.1,function()
                        assert(tries<5,tostring(errors).." failed blocks at y="..y)
                        if errors>0 then section(y,tries+1) else section(y+32,0) end
                    end)
                end
            end)
        end
        section(p1.y,0)
    end)
end)
