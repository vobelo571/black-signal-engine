#pragma once
// Black Signal authored Lua adapter; no game paths or replacement XML.
namespace black_signal {
static const char xml_cache_suffix[] = R"BSXML(
do
local Cache = (function()
-- Black Signal prototype: object-local parsed element memoization.
-- Does not cache XML, queries, callbacks, or mutable result tables.
local M = {}
local decorated = setmetatable({}, {__mode='k'})
function M.decorate(object, limit)
    if decorated[object] then return object end
    limit = limit or 4096
    local original = object.getElement
    local originalIsElement = object.isElement
    local explode, explodeLim, trimFn, gsplit = str_explode, str_explode_lim, trim, string.gsplit
    local entries, count = setmetatable({}, {__mode='k'}), 0
    local function standard(value)
        if type(value) ~= 'table' or getmetatable(value) ~= nil
            or type(value.name) ~= 'string' or type(value.attr) ~= 'table'
            or getmetatable(value.attr) ~= nil then return false end
        for key in pairs(value) do
            if key ~= 'name' and key ~= 'attr' then return false end
        end
        for key, item in pairs(value.attr) do
            if type(key) ~= 'string' or (type(item) ~= 'string' and type(item) ~= 'boolean') then return false end
        end
        return true
    end
    local function clone(value)
        local attrs = {}
        for key, item in pairs(value.attr) do attrs[key] = item end
        return {name=value.name, attr=attrs}
    end
    object.getElement = function(self, node)
        -- Replaced helpers may have different behavior or observable side effects.
        if self ~= object or type(node) ~= 'table' or getmetatable(node) ~= nil
            or self.isElement ~= originalIsElement
            or str_explode ~= explode or str_explode_lim ~= explodeLim
            or trim ~= trimFn or string.gsplit ~= gsplit then
            return original(self, node)
        end
        if not self:isElement(node) then return nil end
        local entry = entries[node]
        if entry and entry.raw == node.el then return clone(entry.parsed) end
        local parsed = original(self, node)
        if not parsed then return nil end
        if not standard(parsed) then return parsed end
        if not entry then
            if count >= limit then
                entries, count = setmetatable({}, {__mode='k'}), 0
            end
            count = count + 1
        end
        entries[node] = {raw=node.el, parsed=clone(parsed)}
        return parsed
    end
    decorated[object] = true
    return object
end
function M.install(core, limit)
    local original = core.xml_object
    core.xml_object = function(...)
        return M.decorate(original(...), limit)
    end
    return original
end
return M

end)()
Cache.install(getfenv(1), 4096)
end
)BSXML";
}
