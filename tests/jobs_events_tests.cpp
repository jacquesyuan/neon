#include "catch_amalgamated.hpp"

#include "events/event_bus.h"
#include "jobs/job_system.h"
#include "jobs/scheduler.h"

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

namespace {

struct Damage {
    int amount = 0;
};

struct HealthChanged {
    int value = 0;
};

} // namespace

TEST_CASE("job system executes submitted and parallel jobs", "[jobs]") {
    neon::jobs::JobSystem pool(2);
    std::atomic<int> completed{0};
    std::vector<std::future<void>> futures;
    for (int i = 0; i < 20; ++i) {
        futures.push_back(pool.submit([&completed] { completed.fetch_add(1); }));
    }
    for (auto& future : futures) future.get();
    REQUIRE(completed.load() == 20);

    std::vector<int> values(64, -1);
    pool.parallel_for(values.size(), [&](neon::usize i) {
        values[i] = static_cast<int>(i * 3);
    });
    for (neon::usize i = 0; i < values.size(); ++i)
        REQUIRE(values[i] == static_cast<int>(i * 3));
}

TEST_CASE("task scheduler honors dependencies and detects cycles", "[jobs]") {
    neon::jobs::JobSystem pool(2);
    neon::jobs::TaskScheduler scheduler;
    std::mutex order_mutex;
    std::vector<std::string> order;
    auto record = [&](const char* name) {
        std::lock_guard<std::mutex> lock(order_mutex);
        order.emplace_back(name);
    };

    const auto first = scheduler.add_task("first", [&] { record("first"); });
    const auto second = scheduler.add_task("second", [&] { record("second"); }, {first});
    const auto third = scheduler.add_task("third", [&] { record("third"); }, {first});
    scheduler.add_task("last", [&] { record("last"); }, {second, third});
    scheduler.run_all(pool);

    REQUIRE(order.size() == 4);
    const auto position = [&](const std::string& name) {
        return std::find(order.begin(), order.end(), name) - order.begin();
    };
    REQUIRE(position("first") < position("second"));
    REQUIRE(position("first") < position("third"));
    REQUIRE(position("second") < position("last"));
    REQUIRE(position("third") < position("last"));

    neon::jobs::TaskScheduler cyclic;
    const auto a = cyclic.add_task("a", [] {}, {1});
    cyclic.add_task("b", [] {}, {a});
    REQUIRE_THROWS_AS(cyclic.run_all(pool), std::runtime_error);
}

TEST_CASE("event bus delivers typed events and supports unsubscription", "[events]") {
    neon::events::EventBus bus;
    int damage_total = 0;
    int health_total = 0;

    const auto damage_subscription = bus.subscribe<Damage>(
        [&](const Damage& damage) { damage_total += damage.amount; });
    bus.subscribe<HealthChanged>([&](const HealthChanged& changed) {
        health_total = changed.value;
    });

    bus.publish(Damage{7});
    bus.publish(HealthChanged{42});
    REQUIRE(damage_total == 7);
    REQUIRE(health_total == 42);
    REQUIRE(bus.subscriber_count<Damage>() == 1);
    REQUIRE(bus.subscriber_count<HealthChanged>() == 1);

    bus.unsubscribe(damage_subscription);
    bus.publish(Damage{100});
    REQUIRE(damage_total == 7);
    REQUIRE(bus.subscriber_count<Damage>() == 0);

    bus.clear();
    REQUIRE(bus.subscriber_count<HealthChanged>() == 0);
}

TEST_CASE("event callbacks may change subscriptions safely", "[events]") {
    neon::events::EventBus bus;
    int calls = 0;
    neon::events::Subscription subscription;
    subscription = bus.subscribe<Damage>([&](const Damage&) {
        ++calls;
        bus.unsubscribe(subscription);
    });

    bus.publish(Damage{1});
    bus.publish(Damage{1});
    REQUIRE(calls == 1);
    REQUIRE(bus.subscriber_count<Damage>() == 0);
}
