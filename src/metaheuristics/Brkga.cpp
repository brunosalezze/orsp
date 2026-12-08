/**
 * @file Brkga.cpp
 * @brief BRKGA-QL of the paper (Section 4.3.1, Algorithm "BRKGA-QL") and the same BRKGA with
 *        fixed parameters ("BRKGA without Q-learning").
 *
 * Sources: BRKGA_QL.cpp of the case-study program (Q-learning with one Q-table per parameter,
 * epsilon-greedy policy, population resizing) and BRKGA_CS.h of RKO v1.0 (blending crossover,
 * clustering-based local search, elite pool). Choices that follow the paper rather than the
 * code, and bugs fixed:
 *  - the reward is ((best_{j-1} / best_j) - 1) / |P| (paper, reward equation); the codes used
 *    1 + t / T or 1 + 1 / p (an integer division);
 *  - the mutation states are {0.01, ..., 0.05} (paper) instead of {0.05, ..., 0.25};
 *  - elite individuals that are not community representatives are shaken (paper); RKO v1.0
 *    meant to mix them with random keys with probability rho_e but, rho_e being passed as an
 *    int (0), replaced all their keys by random values;
 *  - label propagation visits the vertices in the shuffled order (RKO v1.0 shuffled the order
 *    but did not use it) with this worker's random generator (not std::random_device), keeps
 *    the current label on ties and stops after 100 passes at most;
 *  - a community whose members were all improved by local search is not searched again;
 *  - the Pearson correlation of a constant key vector is taken as 0 (it was NaN);
 *  - population sorts are stable, so a run is reproducible on any standard library.
 */

#include "metaheuristics/Metaheuristics.h"
#include "rko/LocalSearch.h"
#include "rko/Operators.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace metaheuristics {

namespace {

using rko::Solution;

/// Q-learning agent of one parameter: its actions are the candidate values of the parameter.
class ParameterAgent {
public:
    explicit ParameterAgent(std::vector<double> values)
        : values_(std::move(values)), q_(values_.size(), 0.0) {}  // Q-table starts at 0 (paper)

    /// Epsilon-greedy choice: a random value with probability epsilon, otherwise the value with
    /// the largest Q (ties broken uniformly at random).
    void choose(util::Random& rng, double epsilon) {
        const int size = static_cast<int>(values_.size());
        if (rng.uniform() < epsilon) {
            action_ = rng.integer(0, size - 1);
            return;
        }
        int ties = 0;
        for (int a = 0; a < size; ++a) {
            const double q = q_[static_cast<std::size_t>(a)];
            const double best = q_[static_cast<std::size_t>(action_)];
            if (ties == 0 || q > best) {
                action_ = a;
                ties = 1;
            } else if (q == best && rng.integer(0, ties++) == 0) {
                action_ = a;  // reservoir sampling among equal values
            }
        }
    }

    /// Q(s, a) <- Q(s, a) + lf (R + df max_a' Q(s, a') - Q(s, a)) for the last action (paper, Q-learning equation).
    void update(double reward, double learningRate, double discount) {
        const double maxQ = *std::ranges::max_element(q_);
        double& q = q_[static_cast<std::size_t>(action_)];
        q += learningRate * (reward + discount * maxQ - q);
    }

    [[nodiscard]] double value() const { return values_[static_cast<std::size_t>(action_)]; }
    [[nodiscard]] double largest() const { return *std::ranges::max_element(values_); }

private:
    std::vector<double> values_;
    std::vector<double> q_;
    int action_ = 0;
};

class Brkga {
public:
    Brkga(rko::SearchContext& context, bool qLearning)
        : context_(context),
          rng_(context.rng()),
          parameters_(context.parameters().brkga),
          qLearning_(qLearning),
          populationAgent_(parameters_.populationStates),
          eliteAgent_(parameters_.eliteStates),
          mutationAgent_(parameters_.mutationStates),
          inheritanceAgent_(parameters_.inheritanceStates) {}

    void run() {
        initialize();
        while (!context_.stop()) {
            ++generation_;
            ++generationsWithoutImprovement_;
            if (qLearning_) chooseParameters();
            if (!evolve()) return;

            bool improved = false;
            if (population_[0].cost < bestFitness_) {
                const double reward = ((bestFitness_ / population_[0].cost) - 1.0) / static_cast<double>(size());
                bestFitness_ = population_[0].cost;
                bestGeneration_ = generation_;
                generationsWithoutImprovement_ = 0;
                improved = true;
                context_.offerToPool(population_[0]);
                if (qLearning_) updateQTables(reward);
            }

            if (parameters_.localSearch &&
                (improved || generationsWithoutImprovement_ > parameters_.stagnationGenerations)) {
                generationsWithoutImprovement_ = 0;
                intensify();
            }

            if (generation_ - bestGeneration_ > context_.numKeys()) restart();
        }
    }

private:
    [[nodiscard]] int size() const { return static_cast<int>(population_.size()); }

    /// Number of elite individuals: floor(|P| p_e), kept in [1, |P| - 1].
    [[nodiscard]] int eliteSize() const {
        return std::clamp(static_cast<int>(size() * elite_), 1, size() - 1);
    }

    void sortPopulation() { std::ranges::stable_sort(population_, rko::byCost); }

    void initialize() {
        int initialSize = parameters_.populationSize;
        if (qLearning_) {
            // Start with the largest population, as in the case-study BRKGA-QL.
            initialSize = static_cast<int>(populationAgent_.largest());
        } else {
            elite_ = parameters_.eliteFraction;
            mutation_ = parameters_.mutationRate;
            inheritance_ = parameters_.eliteInheritance;
        }
        initialSize = std::max(2, initialSize);
        population_.reserve(static_cast<std::size_t>(initialSize));
        for (int i = 0; i < initialSize && !context_.stop(); ++i) population_.push_back(context_.randomSolution());
        if (population_.size() < 2) {
            while (population_.size() < 2) population_.push_back(context_.randomSolution());
        }
        sortPopulation();
        bestFitness_ = population_[0].cost;
        context_.offerToPool(population_[0]);
    }

    /// Step 4-5 of the algorithm: schedules of epsilon and lf, then one action per parameter.
    void chooseParameters() {
        const double t = context_.shared().progress();
        epsilon_ = std::pow(parameters_.minEpsilon, t);                 // 1 -> min epsilon (exponential)
        learningRate_ = 1.0 - (1.0 - parameters_.minLearningRate) * t;  // 1 -> min lf (linear)
        populationAgent_.choose(rng_, epsilon_);
        eliteAgent_.choose(rng_, epsilon_);
        mutationAgent_.choose(rng_, epsilon_);
        inheritanceAgent_.choose(rng_, epsilon_);
        elite_ = eliteAgent_.value();
        mutation_ = mutationAgent_.value();
        inheritance_ = inheritanceAgent_.value();
        resize(std::max(2, static_cast<int>(populationAgent_.value())));
    }

    void updateQTables(double reward) {
        const double discount = parameters_.discountFactor;
        populationAgent_.update(reward, learningRate_, discount);
        eliteAgent_.update(reward, learningRate_, discount);
        mutationAgent_.update(reward, learningRate_, discount);
        inheritanceAgent_.update(reward, learningRate_, discount);
    }

    /**
     * @brief Changes the population size (UpdatePopulationSize of the original codes).
     *
     * Shrinking keeps the new elite set and the non-elite individuals that follow the old elite
     * boundary (proportional pruning); growing adds children of random elite and non-elite
     * parents of the current population.
     */
    void resize(int newSize) {
        const int oldSize = size();
        if (newSize < oldSize) {
            const int newElite = std::clamp(static_cast<int>(newSize * elite_), 1, newSize - 1);
            const int oldElite = std::clamp(static_cast<int>(oldSize * elite_), 1, oldSize - 1);
            // Elite [0, newElite) stays; non-elite positions take the individuals from oldElite on.
            const int shift = std::max(0, oldElite - newElite);
            for (int i = newElite; i < newSize; ++i) {
                const int from = std::min(oldSize - 1, i + shift);
                if (from != i) population_[static_cast<std::size_t>(i)] = std::move(population_[static_cast<std::size_t>(from)]);
            }
            population_.resize(static_cast<std::size_t>(newSize));
        } else if (newSize > oldSize) {
            const int oldElite = std::clamp(static_cast<int>(oldSize * elite_), 1, oldSize - 1);
            population_.resize(static_cast<std::size_t>(newSize));
            for (int k = oldSize; k < newSize; ++k) {
                if (context_.stop()) {
                    population_.resize(static_cast<std::size_t>(k));
                    break;
                }
                const Solution& a = population_[static_cast<std::size_t>(rng_.integer(0, oldElite - 1))];
                const Solution& b = population_[static_cast<std::size_t>(rng_.integer(oldElite, oldSize - 1))];
                Solution& child = population_[static_cast<std::size_t>(k)];
                rko::blend(context_, a, b, 1, inheritance_, mutation_, child);
                context_.evaluate(child);
            }
            sortPopulation();
        }
    }

    /// Step 6: elite set copied, the rest created by blending an elite and a non-elite parent.
    /// @return false if the run stopped in the middle of the generation.
    bool evolve() {
        const int elite = eliteSize();
        const int total = size();
        next_.resize(population_.size());
        for (int i = 0; i < elite; ++i) next_[static_cast<std::size_t>(i)] = population_[static_cast<std::size_t>(i)];
        for (int i = elite; i < total; ++i) {
            if (context_.stop()) return false;
            const Solution& a = population_[static_cast<std::size_t>(rng_.integer(0, elite - 1))];
            const Solution& b = population_[static_cast<std::size_t>(rng_.integer(elite, total - 1))];
            Solution& child = next_[static_cast<std::size_t>(i)];
            rko::blend(context_, a, b, 1, inheritance_, mutation_, child);
            context_.evaluate(child);
        }
        population_.swap(next_);
        sortPopulation();
        return true;
    }

    /// Step 8: clustering of the elite set, local search on community representatives,
    /// shaking of the other elite individuals (the best individual is never shaken).
    void intensify() {
        const int elite = eliteSize();
        clusterElite(elite);
        for (int i = 1; i < elite; ++i) {
            Solution& individual = population_[static_cast<std::size_t>(i)];
            if (individual.promising) continue;
            if (context_.stop()) return;
            rko::shake(context_, individual, parameters_.shakingBetaMin, parameters_.shakingBetaMax);
            context_.evaluate(individual);
        }
        int searched = 0;
        for (int i = 0; i < elite && !context_.stop(); ++i) {
            Solution& individual = population_[static_cast<std::size_t>(i)];
            if (!individual.promising || individual.searched) continue;
            if (searched++ < parameters_.rvndRepresentatives) {
                rko::rvnd(context_, individual);
            } else {
                rko::nelderMeadSearch(context_, individual);
                individual.searched = true;
            }
            if (individual.cost < bestFitness_) {
                bestFitness_ = individual.cost;
                bestGeneration_ = generation_;
                context_.offerToPool(individual);
            }
        }
        sortPopulation();
    }

    /**
     * @brief Finds communities of similar elite individuals (IC, LP and PromisingLP of the
     *        original codes) and marks one representative per community as promising: its
     *        best member not yet improved by local search, or its best member if all were.
     */
    void clusterElite(int elite) {
        const int n = context_.numKeys();
        // Centred and normalised keys: the Pearson correlation is then a dot product.
        standardized_.assign(static_cast<std::size_t>(elite) * static_cast<std::size_t>(n), 0.0);
        for (int i = 0; i < elite; ++i) {
            const std::vector<double>& keys = population_[static_cast<std::size_t>(i)].keys;
            const double mean = std::accumulate(keys.begin(), keys.end(), 0.0) / n;
            double norm = 0.0;
            for (double key : keys) norm += (key - mean) * (key - mean);
            norm = std::sqrt(norm);
            if (norm == 0.0) continue;  // constant vector: no correlation with anything
            double* z = &standardized_[static_cast<std::size_t>(i) * static_cast<std::size_t>(n)];
            for (int k = 0; k < n; ++k) z[k] = (keys[static_cast<std::size_t>(k)] - mean) / norm;
        }

        adjacency_.assign(static_cast<std::size_t>(elite), {});
        for (int i = 0; i + 1 < elite; ++i) {
            const double* zi = &standardized_[static_cast<std::size_t>(i) * static_cast<std::size_t>(n)];
            for (int j = i + 1; j < elite; ++j) {
                const double* zj = &standardized_[static_cast<std::size_t>(j) * static_cast<std::size_t>(n)];
                double correlation = 0.0;
                for (int k = 0; k < n; ++k) correlation += zi[k] * zj[k];
                if (correlation > parameters_.similarityThreshold) {
                    adjacency_[static_cast<std::size_t>(i)].push_back({j, correlation});
                    adjacency_[static_cast<std::size_t>(j)].push_back({i, correlation});
                }
            }
        }

        propagateLabels(elite);

        // One representative per community (population is sorted, so the first member is the best).
        std::vector<int> firstMember(static_cast<std::size_t>(elite), -1);
        std::vector<int> firstUnsearched(static_cast<std::size_t>(elite), -1);
        for (int i = 0; i < elite; ++i) {
            Solution& individual = population_[static_cast<std::size_t>(i)];
            individual.community = labels_[static_cast<std::size_t>(i)];
            individual.promising = false;
            const auto label = static_cast<std::size_t>(individual.community);
            if (firstMember[label] < 0) firstMember[label] = i;
            if (firstUnsearched[label] < 0 && !individual.searched) firstUnsearched[label] = i;
        }
        for (std::size_t label = 0; label < firstMember.size(); ++label) {
            if (firstMember[label] < 0) continue;
            const int representative = firstUnsearched[label] >= 0 ? firstUnsearched[label] : firstMember[label];
            population_[static_cast<std::size_t>(representative)].promising = true;
        }
    }

    /// Label propagation on the similarity graph: each vertex repeatedly takes the label with
    /// the largest total edge weight among its neighbours, until no label changes.
    void propagateLabels(int elite) {
        labels_.resize(static_cast<std::size_t>(elite));
        std::iota(labels_.begin(), labels_.end(), 0);
        order_.resize(static_cast<std::size_t>(elite));
        std::iota(order_.begin(), order_.end(), 0);
        weights_.assign(static_cast<std::size_t>(elite), 0.0);
        std::vector<int> touched;

        constexpr int kMaxPasses = 100;
        for (int pass = 0; pass < kMaxPasses; ++pass) {
            bool moved = false;
            rng_.shuffle(std::span<int>(order_));
            for (int vertex : order_) {
                const auto& edges = adjacency_[static_cast<std::size_t>(vertex)];
                if (edges.empty()) continue;
                touched.clear();
                for (const auto& [neighbor, weight] : edges) {
                    const int label = labels_[static_cast<std::size_t>(neighbor)];
                    if (weights_[static_cast<std::size_t>(label)] == 0.0) touched.push_back(label);
                    weights_[static_cast<std::size_t>(label)] += weight;
                }
                const int current = labels_[static_cast<std::size_t>(vertex)];
                int bestLabel = current;
                double bestWeight = weights_[static_cast<std::size_t>(current)];
                for (int label : touched) {
                    const double weight = weights_[static_cast<std::size_t>(label)];
                    if (weight > bestWeight || (weight == bestWeight && bestLabel != current && label < bestLabel)) {
                        bestLabel = label;
                        bestWeight = weight;
                    }
                }
                for (int label : touched) weights_[static_cast<std::size_t>(label)] = 0.0;
                if (bestLabel != current) {
                    labels_[static_cast<std::size_t>(vertex)] = bestLabel;
                    moved = true;
                }
            }
            if (!moved) break;
        }
    }

    /// New random population, keeping the best individual (after n generations without improvement).
    void restart() {
        bestGeneration_ = generation_;
        for (std::size_t i = 1; i < population_.size(); ++i) {
            if (context_.stop()) return;
            population_[i] = context_.randomSolution();
        }
        sortPopulation();
        bestFitness_ = population_[0].cost;
    }

    rko::SearchContext& context_;
    util::Random& rng_;
    const rko::BrkgaParameters& parameters_;
    bool qLearning_;

    ParameterAgent populationAgent_;
    ParameterAgent eliteAgent_;
    ParameterAgent mutationAgent_;
    ParameterAgent inheritanceAgent_;
    double epsilon_ = 1.0;
    double learningRate_ = 1.0;

    // Current BRKGA parameters (p_e, mu, rho_e); |P| is the population size.
    double elite_ = 0.20;
    double mutation_ = 0.03;
    double inheritance_ = 0.70;

    std::vector<Solution> population_;
    std::vector<Solution> next_;
    double bestFitness_ = 0.0;
    long long generation_ = 0;
    long long bestGeneration_ = 0;
    int generationsWithoutImprovement_ = 0;

    // Work buffers of the clustering.
    std::vector<double> standardized_;
    std::vector<std::vector<std::pair<int, double>>> adjacency_;
    std::vector<int> labels_;
    std::vector<int> order_;
    std::vector<double> weights_;
};

}  // namespace

void runBrkga(rko::SearchContext& context, bool qLearning) {
    Brkga brkga(context, qLearning);
    brkga.run();
}

}  // namespace metaheuristics
