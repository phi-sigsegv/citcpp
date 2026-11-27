#ifndef DETAIL_COVERAGE_MAP_HPP_
#define DETAIL_COVERAGE_MAP_HPP_

#include <cstdint>
#include <memory>
#include <vector>

#include "binom_coeff_table.hpp"
#include "bitset.hpp"
#include "datatypes_config.hpp"
#include "internal_model.hpp"
#include "internal_test_set.hpp"

namespace citcpp {
namespace detail {

class ipog_coverage_map;

/**
 * The state shared by an ipog_coverage_map and the views on its parameter
 * combinations. It is heap-allocated, so that its address stays stable when
 * the coverage map is moved.
 */
struct ipog_coverage_map_storage {
    // Coverage and validity bits of all tuples, in the physical layout
    // described at ipog_coverage_map (plus one extra word, so that 64-bit
    // windows can be read and written at any bit position).
    std::vector<std::uint64_t> covered;
    std::vector<std::uint64_t> valid;
    // Number of tuples per value of the fixed last parameter.
    std::uint64_t tuples_per_value = 0;
    // E[k][j]: number of k-tuples over the earlier positions [0, j) (see
    // ipog_coverage_map). The domain size of the parameter at position q is
    // E[1][q + 1] - E[1][q], and E[k][q] is the physical index weight of its
    // value as the (k+1)-th earlier parameter of a combination.
    std::vector<std::vector<std::uint64_t>> E;
    // Model parameter index -> its position in the parameter index map (only
    // meaningful for the parameters of the map).
    std::vector<std::uint32_t> position_of_parameter;
    // Per parameter combination: the number of tuples marked covered. (Kept
    // apart from the combinations, so that the kernels touch few cache lines.)
    std::vector<std::uint32_t> num_covered;
    // Per parameter combination: the number of tuples marked covered that
    // are invalid (see ipog_coverage_map_param_combo::count_invalid()).
    std::vector<std::uint32_t> num_invalid;
};

/**
 * One parameter combination of an ipog_coverage_map: t-1 earlier parameters
 * plus the fixed last parameter. Its tuples are addressed by their values,
 * one per parameter in the order of get_parameter_indices(), or by a test
 * that assigns all parameters of the combination; they are mapped to the
 * physical layout internally.
 */
class ipog_coverage_map_param_combo {
  public:
    typedef std::uint32_t size_type;

    const param_vector& get_parameter_indices() const { return param_indices_; }

    /**
     * Returns the number of tuples of this parameter combination.
     */
    size_type size() const { return size_; }

    /**
     * Checks if all tuples are marked as covered.
     */
    bool all_covered() const {
      return storage_->num_covered[index_] == size_;
    }

    /**
     * Marks the tuple with the given values as covered and returns whether it
     * was covered before.
     */
    bool test_and_set_covered(const value_vector& values) {
      return test_and_set_covered_at(
          physical_index([&](std::size_t k) { return values[k]; }));
    }

    /**
     * Counts a tuple marked covered as invalid: it is marked covered, since
     * no test has to cover it, but is not one of the valid tuples (see
     * num_valid()).
     */
    void count_invalid() { ++storage_->num_invalid[index_]; }

    /**
     * Returns the number of tuples marked covered but not counted invalid
     * (see count_invalid()): the tuples covered by valid tests. Once all
     * tuples are marked covered, it is the number of valid tuples.
     */
    size_type num_valid() const {
      return storage_->num_covered[index_] - storage_->num_invalid[index_];
    }

    bool is_valid(const value_vector& values) const {
      const std::uint64_t i =
          physical_index([&](std::size_t k) { return values[k]; });
      return (storage_->valid[i >> 6] >> (i & 63)) & 1;
    }

    /**
     * If the given test assigns all parameters of this combination, marks the
     * tuple of its values as covered and valid. Returns whether that tuple
     * was not covered before.
     */
    bool cover_tuple_of(const test& t) {
      const std::vector<int>& test_values = t.get_values();
      for (const auto p : param_indices_) {
        if (test_values[p] < 0) {
          return false;
        }
      }
      const std::uint64_t i = physical_index(
          [&](std::size_t k) { return test_values[param_indices_[k]]; });
      storage_->valid[i >> 6] |= std::uint64_t(1) << (i & 63);
      return !test_and_set_covered_at(i);
    }

  private:
    friend class ipog_coverage_map;

    bool test_and_set_covered_at(std::uint64_t i) {
      const std::uint64_t mask = std::uint64_t(1) << (i & 63);
      std::uint64_t& word = storage_->covered[i >> 6];
      if (word & mask) {
        return true;
      }
      word |= mask;
      ++storage_->num_covered[index_];
      return false;
    }

    // The physical index of the tuple whose k-th parameter has the value
    // value_of(k) (the last one being the fixed last parameter): see the
    // layout at ipog_coverage_map.
    template <typename F>
    std::uint64_t physical_index(F&& value_of) const {
      const std::size_t s = param_indices_.size() - 1;
      const std::vector<std::vector<std::uint64_t>>& E = storage_->E;
      std::uint64_t index =
          base_ + static_cast<std::uint64_t>(value_of(s)) *
                      storage_->tuples_per_value;
      for (std::size_t k = 0; k < s; ++k) {
        const std::uint32_t q =
            storage_->position_of_parameter[param_indices_[k]];
        index += static_cast<std::uint64_t>(value_of(k)) * E[k][q];
      }
      return index;
    }

    ipog_coverage_map_storage* storage_ = nullptr;
    param_vector param_indices_;
    // Physical index of the tuple with all values 0.
    std::uint64_t base_ = 0;
    size_type size_ = 0;
    // Index of this combination in its coverage map.
    size_type index_ = 0;
};

/**
 * This is a quite central data structure in combinatorial testing tools.
 * It keeps track of the coverage of the parameter combinations and their cross
 * product of value combinations (tuples), for the IPOG algorithm: of the
 * parameters at positions [0, ... ,n-1] of a relation, it tracks the
 * combinations of t-1 parameters from [0, ... ,n-2] (the "earlier" ones),
 * each extended by parameter n-1 (the "last" one, the one being added by
 * IPOG).
 *
 * The combinations are available in a fixed order as views
 * (get_coverage_map()), for per-combination access. The hot operations of the
 * horizontal extension (add_gains(), cover()) work on the whole map at once.
 *
 * Physical layout (a mixed-radix combinatorial number system over the earlier
 * parameters): let d_q be the domain size of the parameter at position q, and
 * E_k(j) the number of k-tuples (k parameters with one value each) over the
 * positions [0, j). A tuple with earlier positions i_1 < ... < i_{t-1}, values
 * x_1, ..., x_{t-1}, and value v of the last parameter has the index
 *
 *   v * E_{t-1}(n-1) + sum_k ( E_k(i_k) + x_k * E_{k-1}(i_k) ).
 *
 * The k = 1 term, E_1(i) + x = off(i) + x, is the "value slot" of (i, x).
 * Fixing v and the positions and values of all earlier parameters but the
 * smallest one leaves the tuples for all slots of the positions below the
 * second smallest one, which are contiguous: a "row". A test is represented by
 * the bitset of its value slots, so that the tuples of a row that are
 * contained in the test are found by one word operation per 64 slots.
 */
class ipog_coverage_map {
  public:
    typedef std::vector<ipog_coverage_map_param_combo>::size_type size_type;
    typedef ipog_coverage_map_param_combo second_level_type;

    /**
     * Creates the coverage map for the parameters at positions [0, n-1] of
     * the given parameter index map and strength t, with 1 <= t <= n. The
     * combinations are ordered as the original IPOG implementation enumerated
     * them.
     */
    ipog_coverage_map(unsigned int n, unsigned int t,
                      const internal_model& model,
                      const std::vector<unsigned int>& parameter_index_map,
                      const binom_coeff_table& binomial_coeffs);

    ipog_coverage_map(const ipog_coverage_map& other) = delete;
    ipog_coverage_map(ipog_coverage_map&& other) noexcept = default;
    ~ipog_coverage_map() = default;
    ipog_coverage_map& operator=(const ipog_coverage_map& other) = delete;
    ipog_coverage_map& operator=(ipog_coverage_map&& other) = delete;

    const internal_model& get_model() const { return *model_; }

    const std::vector<unsigned int>& get_parameter_index_map() const {
      return *parameter_index_map_;
    }

    unsigned int get_number_of_parameters_to_select() const { return t_; }

    unsigned long long get_total_number_of_tuples() const {
      return total_num_tuples_;
    }

    std::vector<second_level_type>& get_coverage_map() { return combos_; }

    const std::vector<second_level_type>& get_coverage_map() const {
      return combos_;
    }

    /**
     * Adds to gain_per_value[v], for every value v of the last parameter that
     * is set in valid_values, the number of uncovered tuples with value v
     * whose earlier values are all assigned in the given test.
     */
    void add_gains(const test& t, const bitset_uint64& valid_values,
                   std::vector<unsigned long long>& gain_per_value) const;

    /**
     * Marks the tuples with the given value of the last parameter whose earlier
     * values are all assigned in the given test as covered, and the tuples
     * with any other value set in valid_values as valid. (The valid bits are
     * only meaningful for uncovered tuples.) Returns the number of tuples
     * that were not covered before.
     */
    unsigned long long cover(const test& t, int last_value,
                             const bitset_uint64& valid_values);

    /**
     * Returns the largest number of tuples of a parameter combination known
     * to be valid (see ipog_coverage_map_param_combo::num_valid()), or 0 if
     * there is none. Each of these tuples needs a test of its own, so this is
     * a lower bound of the number of tests, also before all tuples are
     * decided.
     */
    unsigned long long get_max_number_of_valid_tuples() const;

  private:
    // Builds the slot bitset of the test (see the class comment) in
    // test_slots_, and the list of earlier positions with assigned values in
    // assigned_positions_.
    void load_test(const test& t) const;

    // Calls f(row_base, row_length, rank_base) for every row of the loaded
    // test, where row_base is the physical index of the row's first slot for
    // value 0 of the last parameter, and a tuple of the row in a slot of
    // position i belongs to the combination with index rank_base - i (only
    // computed if with_rank is set).
    template <bool with_rank, typename F>
    void for_each_row(F&& f) const;

    const internal_model* model_;
    const std::vector<unsigned int>* parameter_index_map_;
    unsigned int n_;
    unsigned int t_;
    unsigned long long total_num_tuples_ = 0;
    std::unique_ptr<ipog_coverage_map_storage> storage_;
    std::vector<second_level_type> combos_;

    // rank_terms_[l][x] = C(x, l + 1), for the combination ranks (t >= 3).
    std::vector<std::vector<long long>> rank_terms_;
    // Value slot -> earlier position.
    std::vector<std::uint32_t> slot_position_;
    unsigned int last_domain_size_ = 1;

    // Scratch data of load_test().
    mutable std::vector<std::uint64_t> test_slots_;
    mutable std::vector<int> test_values_;
    mutable std::vector<unsigned int> assigned_positions_;
    // Scratch data of add_gains(): the values to compute the gain for.
    mutable std::vector<unsigned int> gain_values_;
    // Scratch data of cover(): offsets of the rows of the values whose valid
    // bits are to be set.
    std::vector<std::uint64_t> valid_row_offsets_;
};

}  // namespace detail
}  // namespace citcpp

#endif /* DETAIL_COVERAGE_MAP_HPP_ */
