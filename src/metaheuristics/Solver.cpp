#include "metaheuristics/Solver.h"

#include "rko/LocalSearch.h"
#include "rko/SearchContext.h"

#include <exception>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace metaheuristics {

SolverResult solve(const rko::DecoderFactory& factory, const SolverOptions& options) {
    if (options.threads < 1) throw std::invalid_argument("the number of threads must be at least 1");

    std::vector<std::unique_ptr<rko::Decoder>> decoders;
    for (int w = 0; w < options.threads; ++w) decoders.push_back(factory());
    const int numKeys = decoders.front()->numKeys();

    rko::SharedState shared(numKeys, options.stop, options.parameters.poolSize);
    std::vector<std::unique_ptr<rko::SearchContext>> contexts;
    for (int w = 0; w < options.threads; ++w) {
        contexts.push_back(std::make_unique<rko::SearchContext>(shared, std::move(decoders[static_cast<std::size_t>(w)]),
                                                                options.parameters,
                                                                util::Random::derive(options.seed, static_cast<std::uint64_t>(w)), w));
    }

    if (numKeys == 0) {
        contexts.front()->randomSolution();  // nothing to optimise: evaluate the empty schedule
    } else {
        rko::createInitialPool(*contexts.front());
        if (options.threads == 1) {
            runMethod(options.method, *contexts.front());
        } else {
            std::exception_ptr failure;
            std::mutex failureMutex;
            {
                std::vector<std::jthread> workers;
                for (auto& context : contexts) {
                    workers.emplace_back([&, worker = context.get()] {
                        try {
                            runMethod(options.method, *worker);
                        } catch (...) {
                            const std::lock_guard lock(failureMutex);
                            if (!failure) failure = std::current_exception();
                            shared.requestStop();
                        }
                    });
                }
            }  // joins all workers
            if (failure) std::rethrow_exception(failure);
        }
    }

    SolverResult result;
    result.best = shared.best();
    result.timeToBest = shared.bestTime();
    result.totalTime = shared.elapsed();
    result.evaluations = shared.evaluations();
    return result;
}

}  // namespace metaheuristics
