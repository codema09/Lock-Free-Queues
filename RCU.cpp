#include <iostream>
#include <thread>
#include <vector>
#include <atomic>
#include <memory>
#include <chrono>
#include <string>
#include <mutex>

std::mutex console_mut;
void log(const std::string& msg) {
    std::lock_guard<std::mutex> lk(console_mut);
    std::cout << msg << std::endl;
}

// ---------------------------------------------------------
// The Shared Resource
// ---------------------------------------------------------
struct RoutingTable {
    int version;
    std::string route_data;

    RoutingTable(int v, std::string d) : version(v), route_data(d) {}
    
    // Destructor to prove when "Reclamation" happens
    ~RoutingTable() {
        // Uncomment to see exactly when old memory is freed
        // log("   -> Old Table (v" + std::to_string(version) + ") Reclaimed/Deleted");
    }
};

// ---------------------------------------------------------
// The Manager using RCU Pattern
// ---------------------------------------------------------
class RCUManager {
    // The "Global Pointer". 
    // In C++20, atomic<shared_ptr> is built-in. 
    // It handles the thread-safe reference counting.
    std::atomic<std::shared_ptr<RoutingTable>> global_table;

public:
    RCUManager() {
        // Initialize with default data
        global_table.store(std::make_shared<RoutingTable>(0, "Default Route"));
    }

    void read_route(int reader_id) {
        // -------------------------------------------------
        // RCU READ PHASE
        // -------------------------------------------------
        // 1. Snapshot: Atomically grab the current pointer.
        //    This is wait-free. We simply increment a ref-count.
        std::shared_ptr<RoutingTable> local_ptr = global_table.load();

        // 2. Read: We now "own" this specific version of the table.
        //    Even if the writer updates 'global_table' right now,
        //    'local_ptr' keeps THIS version alive for us.
        
        // Simulate work
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        std::string msg = "Reader " + std::to_string(reader_id) + 
                          " sees Version " + std::to_string(local_ptr->version) + 
                          " (" + local_ptr->route_data + ")";
        log(msg);

        // 3. Exit Critical Section:
        //    local_ptr goes out of scope. Ref-count decrements.
        //    If we were the last reader of the old version, it gets deleted here.
    }

    void update_route(int new_version, std::string new_data) {
        // -------------------------------------------------
        // RCU UPDATE PHASE
        // -------------------------------------------------
        log("[Writer] Preparing update (Copying)... Readers NOT blocked.");
        
        // 1. Copy & Modify (Construct new data separately)
        //    We do the heavy allocation/setup purely locally.
        auto new_table = std::make_shared<RoutingTable>(new_version, new_data);
        
        // Simulate heavy work
        std::this_thread::sleep_for(std::chrono::milliseconds(2000));

        // 2. Publish (Atomic Swap)
        //    This is the "Commit". It takes nanoseconds.
        //    std::atomic_exchange replaces the pointer and returns the OLD one.
        global_table.store(new_table);
        
        log("[Writer] Swapped Pointer! New readers will see v" + std::to_string(new_version));

        // -------------------------------------------------
        // RCU RECLAIM PHASE (Implicit)
        // -------------------------------------------------
        // In pure C kernel RCU, we would call synchronize_rcu().
        // Here, std::shared_ptr handles it.
        // The old table hangs around in memory until existing readers finish.
    }
};

// ---------------------------------------------------------
// Main Execution (Identical structure to Mutex version)
// ---------------------------------------------------------
int main() {
    RCUManager manager;
    std::vector<std::thread> threads;
    bool running = true;

    // 1. Launch Readers
    for (int i = 0; i < 5; ++i) {
        threads.emplace_back([&manager, i, &running]() {
            while (running) {
                manager.read_route(i);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });
    }

    // 2. Launch Writer
    threads.emplace_back([&manager, &running]() {
        for (int v = 1; v <= 3; ++v) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            manager.update_route(v, "Route_" + std::to_string(v));
        }
        running = false;
    });

    for (auto& t : threads) t.join();
    return 0;
}