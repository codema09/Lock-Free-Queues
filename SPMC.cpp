#include<atomic>
#include<iostream>
#include<vector>
#include <random>
#include <chrono>
#include <thread>
#include <cassert>
#include<algorithm>

using namespace std;

// Use the standard C++17 constant for cache line size
#if __cplusplus >= 201703L
    using std::hardware_destructive_interference_size;
#else
    constexpr std::size_t hardware_destructive_interference_size = 64;
#endif

#define CCHLINE_SZ hardware_destructive_interference_size

template <typename T>
class SPMCQueue {
private:
  T* buf_;
  const size_t cap_; //assuming size is power of 2.
  
  // Producer's data is on its own cache line
  alignas(CCHLINE_SZ) atomic<size_t> WriteHead_{0};
  
  // Consumer's data is on its own cache line to prevent false sharing
  alignas(CCHLINE_SZ) atomic<size_t> ReadHead_{0};

  const size_t MaxProd_;
  vector<atomic<int>> fill_;

public:
    SPMCQueue(size_t cap, size_t mp)
        : cap_(cap),
          MaxProd_(mp),
          fill_(cap)
    {
        buf_ = reinterpret_cast<T*>(new char[(cap_ * sizeof(T))]);
    }

    ~SPMCQueue() {
        delete[] reinterpret_cast<char*>(buf_);
    }

    template<typename UR>
    bool Enque(UR&& val) {
        size_t write_head = WriteHead_.load(memory_order_relaxed);
        size_t idx = write_head & (cap_ - 1);

        if (fill_[idx] == 1) {
            return false; 
        }

        new (&buf_[idx]) T(forward<UR>(val));

        fill_[idx].store(1,memory_order_release);
        // cout<<"->"<<idx<<endl;
        
        WriteHead_.fetch_add(1,memory_order_release);
        return true;
    }

    bool Deque(T &ret) {
        
        size_t read_head = ReadHead_.load(memory_order_relaxed);
        size_t write_head = WriteHead_.load(memory_order_acquire);
        
        // Check if queue is empty
        if (fill_[(read_head & (cap_ - 1))]==0 or read_head >= write_head) {
            return false;
        }
        
        // Try to claim a position atomically
        if (!ReadHead_.compare_exchange_weak(
                read_head, read_head + 1, 
                memory_order_acq_rel, memory_order_relaxed)) {
            return false; // Return if CAS failed
        }
        
        // We successfully claimed position read_head
        size_t idx = read_head & (cap_ - 1);
        ret = move(buf_[idx]);
        buf_[idx].~T();

        // Signal that the slot is now empty for the producer to reuse.
        fill_[idx].store(0, memory_order_release);
        return true;
    }
    size_t GetSize(){
        return (WriteHead_.load() - ReadHead_.load());
    }
    bool IsFull(){
        return GetSize() == cap_;
    }
    bool IsEmpty(){
        return GetSize() == 0;
    }
    bool ProdDone() {
        return ReadHead_.load() >= MaxProd_;
    }
};


const int NUMCONSUMERS = 100;
const int NUMITEMS = 1000000; 
const int CAPACITY = 8192;

void genRandom(vector<uint64_t> &random_numbers){
    std::mt19937_64 eng(std::random_device{}()); 
    std::uniform_int_distribution<uint64_t> dist(std::numeric_limits<uint64_t>::min(), std::numeric_limits<uint64_t>::max());
    random_numbers.reserve(NUMITEMS);
    for (long long i = 0; i < NUMITEMS; ++i) {
        random_numbers.push_back(dist(eng));
    }
}

int main(){
    SPMCQueue<uint64_t> obj(64, NUMITEMS);
    vector<uint64_t> vec1;
    vector<vector<uint64_t>> vec2(NUMCONSUMERS);
    genRandom(vec1);
    vector<uint64_t> vec_bkup = vec1;


    auto lam1 = [&obj,&vec1](){
        int curr = 0;
        while(curr < NUMITEMS){
            if (obj.Enque(move(vec1[curr]))) {
                curr++;
                // cout<<"->"<<curr<<endl;
            }
        }
    };
    
    auto lam2 = [&obj, &vec2](int idx){
        uint64_t i;
        int j=50;
        while (!obj.ProdDone()) {

            if (obj.Deque(i)) {
                vec2[idx].push_back(i);
            }
        }
    };

    vector<thread> threads;
    threads.emplace_back(lam1);
    for(int i = 0; i < NUMCONSUMERS; i++){
        threads.emplace_back(lam2, i);
    }

    for(auto &t : threads) t.join();
    
    std::vector<uint64_t> res_vec;
    size_t total_dequeued = 0;
    for (const auto& vec : vec2) {
        res_vec.insert(res_vec.end(), vec.begin(), vec.end());
        total_dequeued += vec.size();
    }

    sort(res_vec.begin(), res_vec.end());
    sort(vec_bkup.begin(), vec_bkup.end());
    cout<<total_dequeued<<endl;
    assert(vec_bkup == res_vec);

    cout << "EVERYTHING CHECKS OUT" << endl;
    cout << "PRODUCED: " << vec_bkup.size() << ", DEQUEUED: " << res_vec.size() << endl;
    
    return 0;
}