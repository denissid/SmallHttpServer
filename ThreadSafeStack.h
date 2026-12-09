#pragma once 

#include "IOContext.h"

#include <stack>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <memory>
#include <stop_token>
#include <expected>

enum class ThreadStackErr
{
    INTERRUPTED,
    TIMEOUT
};

class ThreadSafeStack
{
		//mutable std::stack <std::shared_ptr<IOContext> > m_stack;
        mutable std::queue<std::shared_ptr<IOContext>> m_stack;
		mutable std::mutex m_mutex;
		mutable std::condition_variable_any cv;

	public:
	
		ThreadSafeStack() = default;

		void AddContext(std::shared_ptr<IOContext> context);
        std::expected<std::shared_ptr<IOContext>, ThreadStackErr>  GetContext(std::stop_token st) const;
 
        size_t GetSize() const;
		~ThreadSafeStack();

	private:
        
		ThreadSafeStack(const ThreadSafeStack&);
		ThreadSafeStack& operator= (const ThreadSafeStack&);
};
