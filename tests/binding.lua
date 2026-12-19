local square = { width=5, height=5 }
local level = {
    templates={square=square},
    rooms={{id=1, templates={"square"}}, {id="1", templates={"square"}}},
    connections={{1,"1"}}
}
local generator = assert(edgar.new_generator(level, {seed=13}))
local layout, err, stats = generator:generate_layout()
assert(layout, err)
assert(stats.status=="success" and stats.iterations>=2)
assert(layout.rooms[1]==layout.by_id[1] and layout.rooms[2]==layout.by_id["1"])
assert(layout.rooms[1].doors[1].to_room=="1")

local function same(a, b)
    return a.x==b.x and a.y==b.y
end
local function add(a, b)
    return {x=a.x+b.x, y=a.y+b.y}
end
local function verify(room, other)
    assert(#room.outline==4)
    for _, door in ipairs(room.doors) do
        if door.to_room==other.id then
            assert(door.from_room==room.id)
            for _, back in ipairs(other.doors) do
                if back.to_room==room.id then
                    assert(back.socket==door.socket)
                    assert(same(add(room.position,door.door_line.from), add(other.position,back.door_line.to)))
                    assert(same(add(room.position,door.door_line.to), add(other.position,back.door_line.from)))
                    return
                end
            end
        end
    end
    error("missing door")
end
verify(layout.rooms[1],layout.rooms[2])
for seed=-10,10 do
    assert(generator:inject_random_generator(seed))
    local a=assert(generator:generate_layout())
    local b=assert(edgar.generate(level,{seed=seed}))
    local c=assert(generator:generate_layout(seed))
    for i,r in ipairs(a.rooms) do
        assert(same(r.position,b.rooms[i].position) and same(r.position,c.rooms[i].position))
        assert(same(r.doors[1].door_line.from,b.rooms[i].doors[1].door_line.from))
    end
end

local hall={
    width=3, height=1,
    doors={
        {from={0,0}, to={0,1}, type="entrance", socket="red"},
        {from={3,1}, to={3,0}, type="exit", socket="red"}
    }
}
local start={
    outline={{0,0},{0,5},{5,5},{5,0}},
    doors={{from={5,3}, to={5,2}, type="exit", socket="red"}}
}
local finish={
    width=5, height=5,
    door_lines={{from={0,2}, to={0,2}, length=1, direction="top", type="entrance", socket="red"}}
}
local directed={
    name="directed", minimum_room_distance=2,
    templates={start=start, hall=hall, finish=finish},
    rooms={{id="start",templates={"start"}},{id=2,templates={"hall"},is_corridor=true},
           {id="exit",templates={"finish"}}},
    connections={{"start",2},{2,"exit"}},
    constraints={{room="start",template="start",position={x=20,y=-40}}}
}
local dungeon=assert(edgar.generate(directed,{seed=0,optimize_corridor_constraints=true}))
local a,h,b=dungeon.by_id.start,dungeon.by_id[2],dungeon.by_id.exit
assert(h.is_corridor and h.room_template=="hall")
assert(a.doors[1].type=="exit" and b.doors[1].type=="entrance")
assert(a.position.x==20 and b.position.x==28 and a.position.y==-40 and b.position.y==-40)
assert(h.position.x==25 and h.position.y==-38 and h.doors[1].socket=="red")
verify(a,h)
verify(h,b)
local lines=assert(edgar.get_configuration_space(finish,start,{direction="from_fixed_to_moving",corridor=hall}))
assert(#lines==1 and lines[1].from.x==8 and lines[1].to.y==0)
assert(#assert(edgar.get_configuration_space(finish,start,{direction="from_moving_to_fixed"}))==0)
local ranges=assert(edgar.get_doors({width=3,height=5,corner_distance=1,door_length=1}))
assert(#ranges==4 and ranges[1].length==1 and ranges[1].direction=="left")
assert(ranges[2].direction=="top" and ranges[2].from.y==1 and ranges[2].to.y==3)
assert(#assert(edgar.get_doors({width=2,height=2,doors={{from={0,0},to={0,0}}}}))==2)
finish.door_lines[1].socket="blue"
local bad,reason,result=edgar.generate(directed)
assert(not bad and reason=="no_solution" and result.status==reason)
finish.door_lines[1].socket="red"

local single={
    templates={rect={width=2,height=5,transformations={"rotate90","mirror_y"}}},
    rooms={{id=0,templates={"rect"}}},
    constraints={{room=0,template="rect",position={3,4},transformation="rotate90"}}
}
local fixed=assert(edgar.generate(single)).by_id[0]
assert(fixed.transformation=="rotate90" and fixed.position.y==4)
level.clusters={{1},{"1"}}
assert(edgar.generate(level,{seed=0,recursive=true,chain_decomposition={tree_component_strategy="depth_first"}}))
assert(edgar.generate(level,{seed=0,chains={{nodes={1}},{nodes={"1"}}},annealing={cycles=1}}))

local empty,msg,run=edgar.generate(level,{max_iterations=0})
assert(empty==nil and msg=="iteration_limit" and run.iterations==0)
empty,msg,run=edgar.generate(level,{max_time_ms=0})
assert(empty==nil and msg=="time_limit" and run.status==msg)
local function rejected(fn,...)
    local value,message,report=fn(...)
    assert(value==nil and type(message)=="string" and #message>0 and report==nil, tostring(message))
end
rejected(edgar.generate)
rejected(edgar.generate,level,{seed=0.2})
rejected(edgar.generate,level,{seed="5"})
rejected(edgar.generate,level,{seed=0/0})
rejected(edgar.generate,level,{max_iterations=-1})
rejected(edgar.generate,level,{rooms_can_touch=1})
rejected(edgar.new_generator,{},false)
rejected(edgar.new_generator,{templates={},rooms={{id=1,templates={"missing"}}}})
rejected(edgar.new_generator,{templates={},rooms={[5]={}}})
rejected(edgar.new_generator,{templates={},rooms={a=true}})
rejected(edgar.new_generator,setmetatable({},{__index=function() error("input metatable called") end}))
rejected(edgar.generate,level,{strict_repeat=true,max_restarts=0})
rejected(generator.generate_layout,{})
rejected(generator.inject_random_generator,generator,2147483648)
rejected(edgar.get_doors,{width=3,height=4,transformations={"other"}})
rejected(edgar.get_doors,{outline={{0,1},{3,4}}})
rejected(edgar.get_doors,{width=2,height=2,doors={{from={1,1},to={1,2}}}})
rejected(edgar.get_configuration_space,square,square,{direction="invalid"})
for i=1,50 do
    rejected(edgar.new_generator,level,{seed=math.huge})
    local temp=assert(edgar.new_generator(level))
    assert(temp:generate_layout(i))
end
if collectgarbage then collectgarbage("collect") end
assert(generator:generate_layout())
-- A protected Lua error must leave both the Lua stack and the generator usable.
for i=1,12 do
    local caught, message = pcall(function()
        assert(generator:generate_layout(i))
        error("protected error", 0)
    end)
    assert(not caught and message=="protected error")
    assert(generator:generate_layout(i))
end
-- A translated Lua error from a nested coroutine must return to the right frame.
local failing=coroutine.create(function()
    local ok,why=xpcall(function() error("inner",0) end, function(e) return e end)
    assert(not ok and why=="inner")
    coroutine.yield("resumed")
    error("outer",0)
end)
local first_ok, first_value=coroutine.resume(failing)
local last_ok, last_value=coroutine.resume(failing)
assert(first_ok and first_value=="resumed")
assert(not last_ok and last_value=="outer" and coroutine.status(failing)=="dead")

local strict=assert(edgar.new_generator(level,{strict_repeat=true,max_restarts=0}))
assert(strict:begin_generation(11))
rejected(strict.step,strict,100000)
assert(not strict:is_generating())
assert(strict:begin_generation() and strict:cancel_generation())
-- Step through a directed hallway, then reuse the same generator synchronously.
local task = assert(edgar.new_generator(directed))
assert(task:begin_generation(3))
assert(task:is_generating())
rejected(task.begin_generation,task)
rejected(task.step,task,0)
rejected(task.step,task,1,-2)
rejected(task.generate_layout,task)
rejected(task.inject_random_generator,task,42)
local previous=0
while task:is_generating() do
    local output,problem,info = task:step(1,1)
    assert(not problem,problem)
    assert(info.iterations>=previous and info.iterations<=previous+1)
    previous=info.iterations
    if output then
        assert(info.status=="success" and not task:is_generating())
        verify(output.by_id.start,output.by_id[2])
        verify(output.by_id[2],output.by_id.exit)
    else
        assert(info.status=="running" and task:is_generating())
    end
end
assert(previous>=2)
assert(not task:cancel_generation())
assert(task:begin_generation())
local x,y,z=task:step(1)
assert(x==nil and y==nil and z.status=="running")
assert(task:cancel_generation() and not task:is_generating())
rejected(task.step,task,1)
assert(task:generate_layout(3))
local async = require "edgar.async"
local co=assert(async.generate(level,{seed=13},1))
local frames=0
repeat
    local ok,output,problem,info=coroutine.resume(co)
    assert(ok,output)
    assert(not problem,problem)
    frames=frames+1
    if coroutine.status(co)=="dead" then
        assert(output and info.status=="success")
        assert(same(output.rooms[2].position,layout.rooms[2].position))
        verify(output.rooms[1],output.rooms[2])
    else
        assert(not output and info.status=="running")
    end
until coroutine.status(co)=="dead"
assert(frames>1)
local immediate=assert(async.generate(level,{seed=7},1))
local cancelled_ok,_,cancel_reason,cancel_info=coroutine.resume(immediate,true)
assert(cancelled_ok and cancel_reason=="cancelled" and cancel_info.iterations==0)
local cancelled=assert(async.generate(level,nil,1))
assert(coroutine.resume(cancelled))
local ok,output,problem,info=coroutine.resume(cancelled,true)
assert(ok and not output and problem=="cancelled" and info.iterations==1)
assert(coroutine.status(cancelled)=="dead")
local limited=assert(async.generate(level,{max_iterations=1},1))
assert(coroutine.resume(limited))
ok,output,problem,info=coroutine.resume(limited)
assert(ok and not output and problem=="iteration_limit" and info.iterations==1)
for i=1,20 do
    local abandoned=assert(async.generate(level,{seed=i},1))
    assert(coroutine.resume(abandoned))
end
if collectgarbage then collectgarbage("collect") end
-- Non-normalized input and all eight transforms. Check the opening in world
-- coordinates independently of the C++ transformation code.
do
    local transform = {
        identity   = function(x,y) return  x,  y end,
        rotate90   = function(x,y) return  y, -x end,
        rotate180  = function(x,y) return -x, -y end,
        rotate270  = function(x,y) return -y,  x end,
        mirror_x   = function(x,y) return  x, -y end,
        mirror_y   = function(x,y) return -x,  y end,
        diagonal13 = function(x,y) return  y,  x end,
        diagonal24 = function(x,y) return -y, -x end,
    }
    local origin = {x=-19,y=27}
    for name,apply in pairs(transform) do
        local function world(x,y)
            local u,v = apply(x,y)
            return {x=origin.x+u, y=origin.y+v}
        end
        local spec = {
            templates={
                first={
                    outline={{-3,-2},{-3,1},{1,1},{1,-2}},
                    doors={{from={1,0},to={1,-1},type="exit",socket="key"}},
                    transformations={name}
                },
                second={
                    width=4, height=3,
                    doors={{from={0,1},to={0,2},type="entrance",socket="key"}},
                    transformations={name}
                }
            },
            rooms={{id=-1,templates={"first"}}, {id=0,templates={"second"}}},
            connections={{-1,0}},
            constraints={
                {room=-1,template="first",position=origin,transformation=name},
                {room=0,template="second",position=world(1,-2),transformation=name}
            }
        }
        local result=assert(edgar.generate(spec,{seed=5}))
        local left,right=result.by_id[-1],result.by_id[0]
        assert(left.transformation==name and right.transformation==name)
        assert(same(left.position,origin) and same(right.position,world(1,-2)))
        verify(left,right)
        local d=left.doors[1].door_line
        local u,v=add(left.position,d.from),add(left.position,d.to)
        assert((same(u,world(1,0)) and same(v,world(1,-1))) or
               (same(v,world(1,0)) and same(u,world(1,-1))),name)
        assert(left.doors[1].type=="exit" and right.doors[1].type=="entrance")
        assert(left.doors[1].socket=="key")
    end
end

-- An available corner on both walls must not connect both corridor endpoints.
do
    local function dot(x,y) return {from={x,y},to={x,y}} end
    local spec={
        templates={
            west={width=2,height=2,doors={dot(2,0)}},
            hall={width=2,height=2,doors={dot(0,0),dot(2,0)}},
            south={width=2,height=2,doors={dot(0,2),dot(2,2)}},
        },
        rooms={{id=1,templates={"west"}},{id=2,templates={"hall"},is_corridor=true},
               {id=3,templates={"south"}}},
        constraints={{room=1,template="west",position={-2,0}},
                     {room=2,template="hall",position={0,0}},
                     {room=3,template="south",position={0,-2}}}
    }
    for _,edges in ipairs({{{1,2},{2,3}},{{3,2},{2,1}}}) do
        spec.connections=edges
        local gen=assert(edgar.new_generator(spec))
        for seed=0,15 do
            local l=assert(gen:generate_layout(seed))
            local corridor=l.by_id[2]
            verify(corridor,l.by_id[1])
            verify(corridor,l.by_id[3])
            assert(not same(corridor.doors[1].door_line.from,corridor.doors[2].door_line.from))
        end
    end
    spec.templates.south.doors={dot(0,2)}
    local l,e,r=edgar.generate(spec)
    assert(not l and e=="no_solution" and r.status==e)
end

-- Two jobs can share the input table, pause at different points, and survive
-- collection. Neither job may observe mutations made after construction.
do
    local spec={
        templates={room={width=5,height=7,transformations={"identity","rotate90"}}},
        rooms={}, connections={{1,2},{2,3},{3,4},{4,1}}
    }
    for id=1,4 do spec.rooms[id]={id=id,templates={"room"}} end
    local function compare(actual,expected)
        assert(#actual.rooms==#expected.rooms)
        for i,r in ipairs(actual.rooms) do
            local ref=expected.rooms[i]
            assert(r.id==ref.id and r.room_template==ref.room_template)
            assert(same(r.position,ref.position) and r.transformation==ref.transformation)
            assert(#r.doors==#ref.doors)
            for k,d in ipairs(r.doors) do
                local other=ref.doors[k]
                assert(d.to_room==other.to_room)
                assert(same(d.door_line.from,other.door_line.from))
                assert(same(d.door_line.to,other.door_line.to))
                verify(r,actual.by_id[d.to_room])
            end
        end
    end
    local jobs={}
    for i,seed in ipairs({-2147483648,2147483647}) do
        local opts={seed=seed,max_iterations=20000}
        local expected,err,stats=edgar.generate(spec,opts)
        assert(expected,err)
        local thread=assert(async.generate(spec,opts,i,0))
        jobs[i]={task=thread,limit=i,expected=expected,iterations=stats.iterations,last=0}
        opts.max_iterations=0
    end
    spec.templates.room.width=-1
    spec.connections[1]={1,1}
    local running,rounds=#jobs,0
    while running>0 do
        rounds=rounds+1
        assert(rounds<=20002)
        for _,job in ipairs(jobs) do
            if job.task then
                local ok,out,err,run=coroutine.resume(job.task)
                assert(ok,out)
                assert(not err,err)
                assert(run.iterations>=job.last and run.iterations<=job.last+job.limit)
                job.last=run.iterations
                if out then
                    assert(run.status=="success" and run.iterations==job.iterations)
                    assert(coroutine.status(job.task)=="dead")
                    compare(out,job.expected)
                    job.task=nil
                    running=running-1
                else
                    assert(run.status=="running" and coroutine.status(job.task)=="suspended")
                end
            end
        end
        if rounds==1 and collectgarbage then collectgarbage("collect") end
    end
    assert(rounds>1)
end

-- Malformed graphs, chains, constraints and budgets should fail before a
-- search starts. A validation failure is distinct from a valid but unsolved graph.
do
    local function graph()
        return {
            rooms={{id="a",templates={"r"}},{id="b",templates={"r"}}},
            templates={r={width=4,height=3}},
            connections={{"a","b"}}
        }
    end
    for _,change in ipairs({
        function(l) l.rooms[2].id="a" end,
        function(l) l.rooms[2].id="" end,
        function(l) l.rooms[1].templates={} end,
        function(l) l.rooms[1].is_corridor=true end,
        function(l) l.connections={} end,
        function(l) l.connections[1]={"a","a"} end,
        function(l) l.connections[1]={"a","missing"} end,
        function(l) l.connections[1]={"a","b",1} end,
        function(l) l.connections[2]={"b","a"} end,
        function(l) l.minimum_room_distance=-1 end,
        function(l) l.templates.r.transformations={} end,
        function(l) l.templates.r.outline={{0,0},{0,2},{2,2},{2,0}} end,
        function(l) l.constraints={{room="a",template="r",transformation="rotate90"}} end,
        function(l) l.constraints={{room="a",template="r"},{room="a",template="r"}} end,
        function(l) l.constraints={{room="b",template="r",position={1}}} end,
        function(l) l.templates.r.doors={} l.templates.r.door_length=1 end,
        function(l) l.templates.r.corner_distance=-1 end,
    }) do
        local l=graph()
        change(l)
        rejected(edgar.new_generator,l)
    end
    for _,opts in ipairs({
        {chains={{nodes={"a"}}}},
        {chains={{nodes={"a","b","a"}}}},
        {chains={{nodes={}}}},
        {recursive=true},
        {max_time_ms=-1},
        {max_restarts=-1},
        {max_branching=0},
        {annealing={cycles=0}},
        {annealing={trials_per_cycle=-1}},
        {chain_decomposition={max_tree_size=0}},
        {chain_decomposition={tree_component_strategy="random"}},
        {repeat_mode_override="unknown"}
    }) do
        rejected(edgar.new_generator,graph(),opts)
    end
    local task=assert(async.generate(graph(),{max_time_ms=0},2))
    local ok,out,msg,report=coroutine.resume(task)
    assert(ok and not out and msg=="time_limit" and report.iterations==0)
    assert(coroutine.status(task)=="dead")
    local invalid,why=async.generate({rooms={}})
    assert(invalid==nil and type(why)=="string")
end
if collectgarbage then collectgarbage("collect") end
print("Edgar Lua checks passed")
