#include "covm_json.hpp"

namespace citcpp {
namespace detail {

coverage_measurement_json::coverage_measurement_json(
    const std::unordered_map<std::string, coverage_measurement>& covm,
    const std::vector<std::size_t>& invalid_test_indices)
    : covm_(covm), invalid_test_indices_(invalid_test_indices) {}

std::ostream& operator<<(std::ostream& os,
                         const coverage_measurement_json& covm_json) {

  const std::unordered_map<std::string, coverage_measurement>& covm =
      covm_json.covm_;
  const std::vector<std::size_t>& invalid_test_indices =
      covm_json.invalid_test_indices_;

  os << "{\n";
  os << "  \"invalid_tests\": [\n";
  for (std::size_t i = 0; i < invalid_test_indices.size(); ++i) {
    os << "    " << invalid_test_indices[i];
    if (i < invalid_test_indices.size() - 1) {
      os << ",";
    }
    os << "\n";
  }
  os << "  ]";
  for (const auto& relation_and_covm : covm) {
    const auto& relation_name = relation_and_covm.first;
    const auto& relation_covm = relation_and_covm.second;

    os << ",\n";
    os << "  \"" << relation_name << "\": {\n";
    os << "    \"num_tuples_to_cover\": "
       << relation_covm.get_number_of_combinations_to_cover() << ",\n";
    os << "    \"lower_bound_num_tests\": "
       << relation_covm.get_lower_bound_number_of_tests() << ",\n";
    os << "    \"tuples_covered_by_tests\": [\n";
    for (std::size_t test_idx = 0;
         test_idx < relation_covm.get_covered_tuples().size(); ++test_idx) {

      const unsigned long long covered_tuples =
          relation_covm.get_covered_tuples()[test_idx];
      os << "      " << covered_tuples;
      if (test_idx < relation_covm.get_covered_tuples().size() - 1) {
        os << ",";
      }
      os << "\n";
    }
    os << "    ],\n";
    os << "    \"num_param_combinations_to_cover\": "
       << relation_covm.get_number_of_param_combos_to_cover() << ",\n";
    os << "    \"param_combinations_coverage\": [\n";
    for (int i = 0; i <= 20; ++i) {
      const double frac = (double)i * 0.05;
      const unsigned long long num_param_combos = relation_covm[frac];

      os << "      {\n";
      os << "        \"coverage\": " << frac * 100.0 << ",\n";
      os << "        \"num_param_combos\": " << num_param_combos << "\n";
      os << "      }";
      if (i < 20) {
        os << ",";
      }
      os << "\n";
    }
    os << "    ]\n";
    os << "  }";
  }
  os << "\n}\n";

  return os;
}

}  // namespace detail
}  // namespace citcpp
