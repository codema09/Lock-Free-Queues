#include<atomic>
#include<iostream>
#include<vector>
#include <random>
#include <chrono>
#include <thread>
#include <cassert>

using namespace std;
#define CCHLINE_SZ hardware_destructive_interference_size
template <typename T>
class SPSC{
private:
  T* buf_;
  const size_t cap_; //assuming size is power of 2.
  alignas(CCHLINE_SZ) atomic<size_t> ReadHead_=0;
  alignas(CCHLINE_SZ) atomic<size_t> WriteHead_=0;
  char extra[(CCHLINE_SZ - sizeof(size_t))];
  
public:
    SPSC(size_t cap):cap_(cap){
        buf_ = reinterpret_cast<T*>(new char[(cap_*(sizeof(T)))]);
    }
    size_t GetSize(){
        return (WriteHead_ - ReadHead_);
    }
    bool IsFull(){
        return GetSize() == cap_;
    }
    bool IsEmpty(){
        return GetSize() == 0;
    }

    template<typename UR>
    bool Enque(UR&& val){
        if(IsFull())return false;//does a memory_order_acquire on read head before it reads.
        new (&buf_[(WriteHead_ & (cap_-1))]) T(forward<UR>(val));
        WriteHead_++;//does a memory_order_release on write head before it writes so ne reordering to execute after it if it was before it
        return true;
    }

    bool Deque(T &ret){
        if(IsEmpty()) return false;
        ret = move(buf_[(ReadHead_ & (cap_-1))]);
        buf_[(ReadHead_ & (cap_-1))].~T();
        ReadHead_++;
        return true;
    }


};

const int NUMCONSUMERS = 1;
const int NUMITEMS = 1000000; 
const int CAPACITY = 1024;

void genRandom(vector<uint64_t> &random_numbers){
    std::mt19937_64 eng(std::random_device{}()); 

    std::uniform_int_distribution<uint64_t> dist(std::numeric_limits<uint64_t>::min(), std::numeric_limits<uint64_t>::max());

    // 3. Create a vector to store the numbers
    const long long num_to_generate = NUMITEMS; // 1 million
    random_numbers.reserve(num_to_generate); // Pre-allocate memory for efficiency

    // 4. Generate and store the numbers
    for (long long i = 0; i < num_to_generate; ++i) {
        random_numbers.push_back(dist(eng));
    }
    return;
}



int main(){
    SPSC<uint64_t> obj(CAPACITY);
    vector<uint64_t> vec1,vec2(NUMITEMS);
    genRandom(vec1);
    vector<uint64_t> vec_bkup = vec1;


    auto lam1 = [&obj,&vec1](){
        int curr = 0;
        while(curr<NUMITEMS){
            while(obj.Enque(move(vec1[curr])) == false);
            curr++;
        }
    };
    auto lam2 = [&obj,&vec2](){
        int curr = 0;

        while(curr<NUMITEMS){
            while(obj.Deque(vec2[curr]) == false);
            curr++;
        }        
    };
    vector<thread> threads;


    threads.emplace_back(lam1);
    threads.emplace_back(lam2);

    threads[0].join();
    threads[1].join();


    assert(vec_bkup == vec2);
    cout<<"EVERYTHING CHECKS OUT"<<"SIZEOF VEC1:"<<vec_bkup.size()<<"SIZEOF VEC2:"<<vec2.size();
    return 0;


}