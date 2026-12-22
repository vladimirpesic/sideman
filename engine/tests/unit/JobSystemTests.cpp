// T1 tests of the job system (plan §10.2, task P2.1): the JSON Schema validator of the API and the scheduler, driven
// with job types defined here. They also run under ThreadSanitizer (the tsan preset).

#include "common/Json.h"
#include "http/JsonSchema.h"
#include "http/Schemas.h"
#include "jobs/Scheduler.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <latch>
#include <stdexcept>
#include <string>
#include <thread>

using namespace sideman;
using namespace sideman::engine;
using namespace std::chrono_literals;

namespace
{
JsonSchema schemaOf(std::string_view text)
{
    auto schema = JsonSchema::compile(text);
    REQUIRE(schema.ok());
    return std::move(schema).value();
}

json::Document parse(std::string_view text)
{
    auto document = json::Document::parse(text);
    REQUIRE(document.ok());
    return std::move(document).value();
}

// The problem of `value` against `schema` as "path: problem", or "" when valid.
std::string problemOf(const JsonSchema& schema, std::string_view value)
{
    const auto document = parse(value);
    const auto problem = schema.validate(document.root());
    return problem ? problem->path + ": " + problem->problem : "";
}

const JsonSchema& embedded(std::string_view name)
{
    const auto schema = embeddedSchema(name);
    REQUIRE(schema.ok());
    return *schema.value();
}

void expectValidStatus(const JobSnapshot& snapshot)
{
    const auto document = parse(snapshot.toJson());
    const auto problem = embedded("job-status.json").validate(document.root());
    INFO(snapshot.toJson());
    CHECK_FALSE(problem.has_value());
}

// Waits until the job has ended, at most 10 s.
JobSnapshot finished(Scheduler& scheduler, const std::string& id)
{
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        const auto snapshot = scheduler.wait(id, std::nullopt, 200ms);
        REQUIRE(snapshot.ok());
        if (isTerminal(snapshot.value().state))
            return snapshot.value();
    }
    FAIL("the job did not end within 10 s");
    return {};
}

// Waits until the job is in `state`, at most 10 s.
void waitForState(Scheduler& scheduler, const std::string& id, JobState state)
{
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        const auto snapshot = scheduler.wait(id, std::nullopt, 50ms);
        REQUIRE(snapshot.ok());
        if (snapshot.value().state == state)
            return;
    }
    FAIL("the job did not reach the expected state within 10 s");
}

std::string submitted(Scheduler& scheduler, std::string_view type, std::string_view params = "{}")
{
    const auto document = parse(params);
    auto id = scheduler.submit(type, document.root());
    REQUIRE(id.ok());
    return std::move(id).value();
}

// Registers a job type; the test stops when that fails.
void add(Scheduler& scheduler, JobType type)
{
    const auto added = scheduler.registerType(std::move(type));
    REQUIRE(added.ok());
}

// The error code of a job, or "" when it has none.
std::string codeOf(const JobSnapshot& snapshot)
{
    return snapshot.error.value_or(Error{}).code;
}

JobType typeNamed(std::string name, Worker worker, std::function<Result<std::string>(json::Value, JobContext&)> run,
                  bool pausable = false)
{
    return JobType{.name = std::move(name),
                   .worker = worker,
                   .pausable = pausable,
                   .params = schemaOf(R"({"type":"object"})"),
                   .run = std::move(run),
                   .check = nullptr};
}

// Counts params.steps steps with progress and an ETA, publishes a partial result, returns {"counted":steps}.
Result<std::string> countSteps(json::Value params, JobContext& context)
{
    const auto steps = params["steps"].asInt64().value_or(0);
    if (context.jobId().size() != 36 || context.pauseRequested())
        return makeError("unexpected_context", "The job id is not a UUID, or a pause is requested.");
    for (std::int64_t step = 1; step <= steps; ++step)
    {
        context.setProgress("counting", step, steps);
        context.setEta(static_cast<double>(steps - step));
    }
    context.publishPartial(R"({"half":true})");
    return std::string(R"({"counted":)") + std::to_string(steps) + "}";
}

// A pausable transfer of params.chunks chunks, counting them in `chunks`; `pausesSeen` counts the pause requests it
// noticed before waiting.
Result<std::string> transferChunks(std::atomic<int>& chunks, std::atomic<int>& pausesSeen, json::Value params,
                                   JobContext& context)
{
    const auto total = params["chunks"].asInt64().value_or(0);
    for (std::int64_t chunk = 0; chunk < total; ++chunk)
    {
        // As a download does: notice the request, release what is held, then wait.
        if (context.pauseRequested())
        {
            pausesSeen.fetch_add(1);
            if (!context.waitWhilePaused())
                return makeError("cancelled", "Stopped.");
        }
        if (context.cancelled())
            return makeError("cancelled", "Stopped.");
        chunks.fetch_add(1);
        context.setProgress("download", chunk + 1, total);
        std::this_thread::sleep_for(2ms);
    }
    return std::string("{}");
}

// Registers "test.download" (pausable, counting into `chunks` and `pausesSeen`) and "test.plain" (not pausable).
void addTransferTypes(Scheduler& scheduler, std::atomic<int>& chunks, std::atomic<int>& pausesSeen)
{
    add(scheduler,
        typeNamed(
            "test.download", Worker::download, [&chunks, &pausesSeen](json::Value params, JobContext& context)
            { return transferChunks(chunks, pausesSeen, params, context); }, true));
    add(scheduler, typeNamed("test.plain", Worker::light,
                             [](json::Value, JobContext&) -> Result<std::string> { return std::string("{}"); }));
}

} // namespace

TEST_CASE("Every embedded API schema compiles", "[schema]")
{
    REQUIRE_FALSE(embeddedSchemaTexts().empty());
    for (const auto& text : embeddedSchemaTexts())
    {
        INFO(text.name);
        CHECK(JsonSchema::compile(text.text).ok());
        CHECK(embeddedSchema(text.name).ok());
    }
    CHECK(embeddedSchema("no-such-schema.json").error().code == "unknown_schema");
}

TEST_CASE("Schemas check types, integers and nulls", "[schema]")
{
    const auto schema = schemaOf(R"({"type":"object","properties":{
        "count":{"type":"integer"},"ratio":{"type":"number"},"name":{"type":["string","null"]},"on":{"type":"boolean"}}})");
    CHECK(problemOf(schema, R"({"count":3,"ratio":0.5,"name":null,"on":true})").empty());
    CHECK(problemOf(schema, R"({"count":3.0})").empty());
    CHECK(problemOf(schema, R"({"count":3.5})") == "/count: must be integer");
    CHECK(problemOf(schema, R"({"ratio":"x"})") == "/ratio: must be number");
    CHECK(problemOf(schema, R"({"name":1})") == "/name: must be null or string");
    CHECK(problemOf(schema, R"({"on":0})") == "/on: must be boolean");
    CHECK(problemOf(schema, "[]") == ": must be object");
}

TEST_CASE("Schemas check required and unexpected members", "[schema]")
{
    const auto schema = schemaOf(R"({"type":"object","properties":{"a":{"type":"string"},"b/c~d":{"type":"integer"}},
        "required":["a"],"additionalProperties":false})");
    CHECK(problemOf(schema, R"({"a":"x"})").empty());
    CHECK(problemOf(schema, R"({})") == "/a: is required");
    CHECK(problemOf(schema, R"({"a":"x","extra":1})") == "/extra: is not allowed");
    CHECK(problemOf(schema, R"({"a":"x","b/c~d":"no"})") == "/b~1c~0d: must be integer");

    const auto typed = schemaOf(R"({"type":"object","additionalProperties":{"type":"integer"}})");
    CHECK(problemOf(typed, R"({"x":1,"y":2})").empty());
    CHECK(problemOf(typed, R"({"x":1,"y":"2"})") == "/y: must be integer");
}

TEST_CASE("Schemas check enums, constants, ranges, lengths and patterns", "[schema]")
{
    const auto schema = schemaOf(R"({"type":"object","properties":{
        "quality":{"enum":["draft","good","best"]},
        "fixed":{"const":{"x":[1,2]}},
        "bpm":{"type":"integer","minimum":30,"maximum":300},
        "gain":{"type":"number","exclusiveMinimum":0,"exclusiveMaximum":1},
        "word":{"type":"string","minLength":2,"maxLength":4},
        "key":{"type":"string","pattern":"^[A-G](#|b)? (major|minor)$"}}})");
    CHECK(
        problemOf(schema, R"({"quality":"good","fixed":{"x":[1,2]},"bpm":120,"gain":0.5,"word":"éé","key":"F# minor"})")
            .empty());
    CHECK(problemOf(schema, R"({"quality":"great"})") == R"(/quality: must be one of "draft", "good", "best")");
    CHECK(problemOf(schema, R"({"fixed":{"x":[2,1]}})") == "/fixed: must be the fixed value of the schema");
    CHECK(problemOf(schema, R"({"bpm":29})") == "/bpm: must be at least 30");
    CHECK(problemOf(schema, R"({"bpm":301})") == "/bpm: must be at most 300");
    CHECK(problemOf(schema, R"({"gain":0})") == "/gain: must be greater than 0");
    CHECK(problemOf(schema, R"({"gain":1})") == "/gain: must be less than 1");
    CHECK(problemOf(schema, R"({"word":"é"})") == "/word: must have at least 2 characters");
    CHECK(problemOf(schema, R"({"word":"abcde"})") == "/word: must have at most 4 characters");
    CHECK(problemOf(schema, R"({"key":"H minor"})") == "/key: must match the pattern ^[A-G](#|b)? (major|minor)$");
}

TEST_CASE("Schemas check arrays item by item", "[schema]")
{
    const auto schema = schemaOf(R"({"type":"array","items":{"type":"string"},"minItems":1,"maxItems":2})");
    CHECK(problemOf(schema, R"(["a"])").empty());
    CHECK(problemOf(schema, "[]") == ": must have at least 1 items");
    CHECK(problemOf(schema, R"(["a","b","c"])") == ": must have at most 2 items");
    CHECK(problemOf(schema, R"(["a",2])") == "/1: must be string");
}

TEST_CASE("Schemas combine subschemas and follow references", "[schema]")
{
    const auto schema = schemaOf(R"({"$defs":{"node":{"type":"object","properties":{
            "value":{"type":"integer"},"next":{"oneOf":[{"type":"null"},{"$ref":"#/$defs/node"}]}}}},
        "type":"object","properties":{
            "list":{"$ref":"#/$defs/node"},
            "either":{"anyOf":[{"type":"string"},{"type":"integer"}]},
            "one":{"oneOf":[{"type":"integer"},{"type":"number","minimum":10}]},
            "both":{"allOf":[{"type":"integer"},{"minimum":5}]},
            "never":false,"anything":true}})");
    CHECK(problemOf(schema, R"({"list":{"value":1,"next":{"value":2,"next":null}},"anything":[1]})").empty());
    CHECK(problemOf(schema, R"({"list":{"value":1,"next":{"value":"x"}}})")
          == "/list/next: does not match any of the allowed forms");
    CHECK(problemOf(schema, R"({"either":true})") == "/either: does not match any of the allowed forms");
    CHECK(problemOf(schema, R"({"one":12})") == "/one: matches more than one of the allowed forms");
    CHECK(problemOf(schema, R"({"one":2})").empty());
    CHECK(problemOf(schema, R"({"both":4})") == "/both: must be at least 5");
    CHECK(problemOf(schema, R"({"never":1})") == "/never: is not allowed");
}

TEST_CASE("Schemas with keywords outside the supported set are refused", "[schema]")
{
    CHECK(JsonSchema::compile(R"({"type":"string","format":"email"})").error().code == "invalid_schema");
    CHECK(JsonSchema::compile(R"({"$ref":"#/$defs/missing"})").error().code == "invalid_schema");
    CHECK(JsonSchema::compile(R"({"$ref":"other.json"})").error().code == "invalid_schema");
    CHECK(JsonSchema::compile(R"({"type":"text"})").error().code == "invalid_schema");
    CHECK(JsonSchema::compile(R"({"pattern":"("})").error().code == "invalid_schema");
    CHECK(JsonSchema::compile(R"({"minLength":-1})").error().code == "invalid_schema");
    CHECK(JsonSchema::compile("[1]").error().code == "invalid_schema");
    CHECK(JsonSchema::compile("not json").error().code == "invalid_schema");
    CHECK(problemOf(JsonSchema(), R"({"anything":[1,"x",null]})").empty());
}

TEST_CASE("A job runs, reports progress and partial results, and succeeds", "[jobs]")
{
    Scheduler scheduler;
    add(scheduler, typeNamed("test.steps", Worker::light, countSteps));
    CHECK(scheduler.registerType(typeNamed("test.steps", Worker::light, nullptr)).error().code == "duplicate_job_type");

    const auto id = submitted(scheduler, "test.steps", R"({"steps":3})");
    const auto done = finished(scheduler, id);
    CHECK(done.state == JobState::succeeded);
    CHECK(done.type == "test.steps");
    CHECK(done.phase == "counting");
    CHECK(done.step == 3);
    CHECK(done.total == 3);
    CHECK(done.etaSeconds == 0.0);
    CHECK(done.partialResult == R"({"half":true})");
    CHECK(done.result == R"({"counted":3})");
    CHECK_FALSE(done.error.has_value());
    CHECK(done.version >= 6); // queued, running, three progress reports … each a visible change
    expectValidStatus(done);
    CHECK_FALSE(scheduler.hasActiveJobs());
}

TEST_CASE("Unknown types and invalid params are refused before a job is queued", "[jobs]")
{
    Scheduler scheduler;
    auto type = typeNamed("test.typed", Worker::light,
                          [](json::Value, JobContext&) -> Result<std::string> { return std::string("{}"); });
    type.params =
        schemaOf(R"({"type":"object","properties":{"bpm":{"type":"integer","minimum":30}},"required":["bpm"]})");
    add(scheduler, std::move(type));

    const auto empty = parse("{}");
    CHECK(scheduler.submit("test.other", empty.root()).error().code == "unknown_job_type");
    const auto missing = scheduler.submit("test.typed", empty.root());
    CHECK(missing.error().code == "invalid_params");
    CHECK(missing.error().message == "params/bpm is required");
    const auto low = parse(R"({"bpm":20})");
    CHECK(scheduler.submit("test.typed", low.root()).error().message == "params/bpm must be at least 30");
    CHECK(scheduler.get("00000000-0000-0000-0000-000000000000").error().code == "job_not_found");
    CHECK(scheduler.cancel("unknown").error().code == "job_not_found");
    CHECK(scheduler.pause("unknown").error().code == "job_not_found");
    CHECK(scheduler.resume("unknown").error().code == "job_not_found");
}

TEST_CASE("Failing, throwing and malformed handlers end the job as failed", "[jobs]")
{
    Scheduler scheduler;
    add(scheduler, typeNamed("test.fails", Worker::light, [](json::Value, JobContext&) -> Result<std::string>
                             { return makeError("out_of_memory", "Not enough memory."); }));
    add(scheduler, typeNamed("test.throws", Worker::light, [](json::Value, JobContext&) -> Result<std::string>
                             { throw std::runtime_error("broken"); }));
    add(scheduler, typeNamed("test.array", Worker::light,
                             [](json::Value, JobContext&) -> Result<std::string> { return std::string("[1,2]"); }));

    const auto failed = finished(scheduler, submitted(scheduler, "test.fails"));
    CHECK(failed.state == JobState::failed);
    CHECK(codeOf(failed) == "out_of_memory");
    expectValidStatus(failed);
    const auto thrown = finished(scheduler, submitted(scheduler, "test.throws"));
    CHECK(thrown.state == JobState::failed);
    CHECK(codeOf(thrown) == "internal_error");
    const auto array = finished(scheduler, submitted(scheduler, "test.array"));
    CHECK(array.state == JobState::failed);
    CHECK(codeOf(array) == "internal_error");
}

TEST_CASE("Jobs of one worker run one at a time in order; workers run side by side", "[jobs]")
{
    Scheduler scheduler;
    std::atomic<int> running{0};
    std::atomic<int> mostAtOnce{0};
    std::mutex orderGuard;
    std::vector<std::int64_t> order;
    add(scheduler, typeNamed("test.light", Worker::light,
                             [&](json::Value params, JobContext&) -> Result<std::string>
                             {
                                 const int now = ++running;
                                 mostAtOnce = std::max(mostAtOnce.load(), now);
                                 std::this_thread::sleep_for(20ms);
                                 {
                                     const std::scoped_lock lock(orderGuard);
                                     order.push_back(params["n"].asInt64().value_or(-1));
                                 }
                                 --running;
                                 return std::string("{}");
                             }));
    std::latch heavyRunning(1);
    std::latch lightSawHeavy(1);
    add(scheduler, typeNamed("test.heavy", Worker::heavy,
                             [&](json::Value, JobContext&) -> Result<std::string>
                             {
                                 heavyRunning.count_down();
                                 lightSawHeavy.wait();
                                 return std::string("{}");
                             }));
    add(scheduler, typeNamed("test.light_during_heavy", Worker::light,
                             [&](json::Value, JobContext&) -> Result<std::string>
                             {
                                 heavyRunning.wait();
                                 lightSawHeavy.count_down();
                                 return std::string("{}");
                             }));

    std::vector<std::string> ids;
    ids.reserve(4);
    for (int n = 0; n < 4; ++n)
        ids.push_back(submitted(scheduler, "test.light", R"({"n":)" + std::to_string(n) + "}"));
    for (const auto& id : ids)
        CHECK(finished(scheduler, id).state == JobState::succeeded);
    CHECK(mostAtOnce == 1);
    CHECK(order == std::vector<std::int64_t>{0, 1, 2, 3});

    // The heavy job only ends once a light job has run while it was running.
    const auto heavy = submitted(scheduler, "test.heavy");
    const auto light = submitted(scheduler, "test.light_during_heavy");
    CHECK(finished(scheduler, light).state == JobState::succeeded);
    CHECK(finished(scheduler, heavy).state == JobState::succeeded);
}

TEST_CASE("Cancelling ends queued jobs at once and running jobs when they notice", "[jobs]")
{
    Scheduler scheduler;
    std::atomic<int> started{0};
    add(scheduler, typeNamed("test.loop", Worker::light,
                             [&](json::Value, JobContext& context) -> Result<std::string>
                             {
                                 ++started;
                                 while (!context.cancelled())
                                     std::this_thread::sleep_for(1ms);
                                 return makeError("cancelled", "Stopped.");
                             }));
    const auto first = submitted(scheduler, "test.loop");
    const auto second = submitted(scheduler, "test.loop");
    waitForState(scheduler, first, JobState::running);
    CHECK(scheduler.hasActiveJobs());

    const auto queued = scheduler.cancel(second);
    REQUIRE(queued.ok());
    CHECK(queued.value().state == JobState::cancelled);
    CHECK(codeOf(queued.value()) == "cancelled");

    REQUIRE(scheduler.cancel(first).ok());
    const auto done = finished(scheduler, first);
    CHECK(done.state == JobState::cancelled);
    expectValidStatus(done);
    CHECK(started == 1);                                                 // the cancelled queued job never ran
    CHECK(scheduler.cancel(first).value().state == JobState::cancelled); // cancelling again changes nothing
    CHECK_FALSE(scheduler.hasActiveJobs());
}

TEST_CASE("A running pausable job pauses and resumes", "[jobs]")
{
    Scheduler scheduler;
    std::atomic<int> chunks{0};
    std::atomic<int> pausesSeen{0};
    addTransferTypes(scheduler, chunks, pausesSeen);

    const auto id = submitted(scheduler, "test.download", R"({"chunks":400})");
    waitForState(scheduler, id, JobState::running);
    const auto paused = scheduler.pause(id);
    REQUIRE(paused.ok());
    CHECK(paused.value().state == JobState::paused);
    CHECK(scheduler.pause(id).value().state == JobState::paused); // pausing again changes nothing
    std::this_thread::sleep_for(30ms);
    const int atPause = chunks.load();
    std::this_thread::sleep_for(60ms);
    CHECK(chunks.load() == atPause); // no progress while paused
    CHECK(scheduler.get(id).value().state == JobState::paused);

    CHECK(scheduler.resume(id).value().state == JobState::running);
    CHECK(finished(scheduler, id).state == JobState::succeeded);
    CHECK(chunks.load() == 400);
    CHECK(pausesSeen.load() == 1); // the handler saw the request before it waited
    CHECK(scheduler.pause(id).error().code == "job_state_conflict");
    CHECK(scheduler.resume(id).error().code == "job_state_conflict");
}

TEST_CASE("A queued pausable job paused in the queue waits until it is resumed", "[jobs]")
{
    Scheduler scheduler;
    std::atomic<int> chunks{0};
    std::atomic<int> pausesSeen{0};
    addTransferTypes(scheduler, chunks, pausesSeen);

    const auto first = submitted(scheduler, "test.download", R"({"chunks":200})");
    waitForState(scheduler, first, JobState::running);
    const auto queued = submitted(scheduler, "test.download", R"({"chunks":1})");
    CHECK(scheduler.pause(queued).value().state == JobState::paused);

    CHECK(finished(scheduler, first).state == JobState::succeeded);
    std::this_thread::sleep_for(50ms);
    CHECK(scheduler.get(queued).value().state == JobState::paused); // never started while paused
    CHECK(scheduler.resume(queued).value().state == JobState::queued);
    CHECK(finished(scheduler, queued).state == JobState::succeeded);
    CHECK(chunks.load() == 201);
}

TEST_CASE("Jobs of other types cannot be paused", "[jobs]")
{
    Scheduler scheduler;
    std::atomic<int> chunks{0};
    std::atomic<int> pausesSeen{0};
    addTransferTypes(scheduler, chunks, pausesSeen);

    const auto plain = submitted(scheduler, "test.plain");
    CHECK(scheduler.pause(plain).error().code == "job_not_pausable");
    CHECK(scheduler.resume(plain).error().code == "job_not_pausable");
    CHECK(finished(scheduler, plain).state == JobState::succeeded);
}

TEST_CASE("A paused job can be cancelled", "[jobs]")
{
    Scheduler scheduler;
    add(scheduler, typeNamed(
                       "test.download", Worker::download,
                       [](json::Value, JobContext& context) -> Result<std::string>
                       {
                           while (context.waitWhilePaused())
                               std::this_thread::sleep_for(1ms);
                           return makeError("cancelled", "Stopped.");
                       },
                       true));
    const auto id = submitted(scheduler, "test.download");
    waitForState(scheduler, id, JobState::running);
    REQUIRE(scheduler.pause(id).ok());
    REQUIRE(scheduler.cancel(id).ok());
    CHECK(finished(scheduler, id).state == JobState::cancelled);
}

TEST_CASE("Waiting returns on the next change, or after the timeout without one", "[jobs]")
{
    Scheduler scheduler;
    std::latch release(1);
    add(scheduler, typeNamed("test.gate", Worker::light,
                             [&](json::Value, JobContext& context) -> Result<std::string>
                             {
                                 release.wait();
                                 context.publishPartial(R"({"key":"D minor"})");
                                 std::this_thread::sleep_for(50ms);
                                 return std::string(R"({"done":true})");
                             }));
    const auto id = submitted(scheduler, "test.gate");
    waitForState(scheduler, id, JobState::running);

    const auto before = scheduler.get(id).value();
    const auto started = std::chrono::steady_clock::now();
    const auto unchanged = scheduler.wait(id, before.version, 150ms);
    CHECK(std::chrono::steady_clock::now() - started >= 140ms);
    CHECK(unchanged.value().version == before.version);

    std::thread opener(
        [&]
        {
            std::this_thread::sleep_for(50ms);
            release.count_down();
        });
    const auto next = scheduler.wait(id, before.version, 5s);
    opener.join();
    REQUIRE(next.ok());
    CHECK(next.value().version > before.version);
    CHECK(next.value().partialResult == R"({"key":"D minor"})");
    CHECK(next.value().state == JobState::running);

    const auto done = finished(scheduler, id);
    const auto started2 = std::chrono::steady_clock::now();
    CHECK(scheduler.wait(id, done.version, 5s).value().state == JobState::succeeded); // ended: returns at once
    CHECK(std::chrono::steady_clock::now() - started2 < 1s);
}

TEST_CASE("Finished jobs are forgotten after the retention time or beyond the kept number", "[jobs]")
{
    Scheduler scheduler(Scheduler::Options{.retention = std::chrono::hours(1), .maxFinishedJobs = 2});
    add(scheduler, typeNamed("test.quick", Worker::light,
                             [](json::Value, JobContext&) -> Result<std::string> { return std::string("{}"); }));
    std::vector<std::string> ids;
    ids.reserve(4);
    for (int n = 0; n < 4; ++n)
    {
        ids.push_back(submitted(scheduler, "test.quick"));
        finished(scheduler, ids.back());
    }
    CHECK(scheduler.get(ids[0]).error().code == "job_not_found");
    CHECK(scheduler.get(ids[1]).error().code == "job_not_found");
    CHECK(scheduler.get(ids[2]).ok());
    CHECK(scheduler.get(ids[3]).ok());

    Scheduler shortLived(Scheduler::Options{.retention = std::chrono::seconds(0), .maxFinishedJobs = 500});
    add(shortLived, typeNamed("test.quick", Worker::light,
                              [](json::Value, JobContext&) -> Result<std::string> { return std::string("{}"); }));
    const auto gone = submitted(shortLived, "test.quick");
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (shortLived.get(gone).ok() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(5ms);
    CHECK(shortLived.get(gone).error().code == "job_not_found");
}

TEST_CASE("Stopping cancels queued and running jobs and refuses new ones", "[jobs]")
{
    Scheduler scheduler;
    std::atomic<bool> returned{false};
    add(scheduler, typeNamed("test.loop", Worker::heavy,
                             [&](json::Value, JobContext& context) -> Result<std::string>
                             {
                                 while (!context.cancelled())
                                     std::this_thread::sleep_for(1ms);
                                 returned = true;
                                 return makeError("cancelled", "Stopped.");
                             }));
    const auto running = submitted(scheduler, "test.loop");
    const auto queued = submitted(scheduler, "test.loop");
    waitForState(scheduler, running, JobState::running);
    scheduler.stop();
    CHECK(returned);
    CHECK(scheduler.get(running).value().state == JobState::cancelled);
    CHECK(scheduler.get(queued).value().state == JobState::cancelled);
    const auto empty = parse("{}");
    CHECK(scheduler.submit("test.loop", empty.root()).error().code == "stopping");
    CHECK_FALSE(scheduler.hasActiveJobs());
    scheduler.stop(); // a second stop changes nothing
}
