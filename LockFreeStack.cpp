#include<bits/stdc++.h>
using namespace std;

template<typename T>
class Node{
    public:
        Node * next = nullptr;
        T value;
        Node(const T& val):value(val){
            cout<<"Node cons\n";
        }
};

template<typename T>
class LockFreeStack{
    private:
        atomic<Node<T>*> head = nullptr;
    public:
        void push(const T& ref){
            Node<T>* to_push = new Node(ref);
            Node<T>* think_head = head.load(std::memory_order_acquire);
            do{to_push->next = think_head;} //put the ptr you thought was head to the next of current head. 
            while(!head.compare_exchange_strong(think_head,to_push));//put global head to local to_push
        }

        Node<T>* pop(){
            // if(head == nullptr) return head; //this could still lead to nullptr dereference.
            Node<T>* think_head = head.load(std::memory_order_acquire);
            Node<T>* replace_head =nullptr;
            do{
                if (think_head == nullptr) {//this will not lead to nullptr deref because think_head->next is the only cause for that and this think_head variable is not a shared variable and cannot be changed in the middle.
                    return nullptr;
                }
                replace_head = think_head->next;
            }
            while(!head.compare_exchange_strong(think_head,replace_head));
            return think_head;
        /*
            Consider the following sequence:
                1.head = A ->B -> C -> D #where all of these are pointers to node class.
                2.thread t1 comes and does a pop in which think_head = A and so replace_head = B,BUT IS IMMEDIATELY PREMPTED
                3.thread t2 comes and successfully pops A,B,C and calls a push which by chance the system reuses the addess of A
                    so the current stack looks like this head = A -> D
                4.t1 gets swapped in and sees think_head(A) matches head(A) and so it puts the stack in this state:
                        head = B(what it thought was the replace_head..)
                5. B could have been returned to the OS and any access to it may cause SEGFAULT or worse it wasn't returned and we have two unkown pointers
                    in our system which manage the same address
                6.ABA problem
                7.Solve by using tags.
        */
        
        }





};