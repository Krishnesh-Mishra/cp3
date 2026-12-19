local workers = {}

function setup(worker)
    table.insert(workers, worker)
end

function init()
    checked = 0
    bad = 0
end

function response(status, headers, body)
    checked = checked + 1
    local plaintext = false
    for name, value in pairs(headers) do
        if string.lower(name) == "content-type" then
            plaintext = string.match(string.lower(value), "^text/plain$") ~= nil or
                        string.match(string.lower(value), "^text/plain[ \t]*;") ~= nil
            break
        end
    end
    if status ~= 200 or body ~= "hello, world!" or not plaintext then
        bad = bad + 1
    end
end

function done(summary, latency, requests)
    local total, errors = 0, 0
    for _, worker in ipairs(workers) do
        total = total + worker:get("checked")
        errors = errors + worker:get("bad")
    end
    io.write(string.format("Response oracle: checked=%d bad=%d\n", total, errors))
end
