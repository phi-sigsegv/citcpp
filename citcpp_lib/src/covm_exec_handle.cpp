#include <algorithm>
#include <citcpp/covm_exec_handle.hpp>

namespace citcpp {

const std::unordered_map<std::string, coverage_measurement>&
covm_exec_result::get_result() const {

  return result_;
}

void covm_exec_result::set_result(
    std::unordered_map<std::string, coverage_measurement> result) {

  result_ = std::move(result);
}

unsigned long long covm_exec_result::get_lower_bound_number_of_tests() const {
  unsigned long long lower_bound = 0;
  for (const auto& relation_and_covm : result_) {
    lower_bound = std::max(
        lower_bound, relation_and_covm.second.get_lower_bound_number_of_tests());
  }
  return lower_bound;
}

const std::vector<std::size_t>& covm_exec_result::get_invalid_test_indices()
    const {

  return invalid_test_indices_;
}

void covm_exec_result::set_invalid_test_indices(
    std::vector<std::size_t> invalid_test_indices) {

  invalid_test_indices_ = std::move(invalid_test_indices);
}

covm_exec_result::covm_result_code covm_exec_result::get_result_code() const {
  return result_code_;
}

void covm_exec_result::set_result_code(covm_result_code result_code) {
  result_code_ = result_code;
}

std::string_view covm_exec_result::get_error_message() const {
  return error_message_;
}

void covm_exec_result::set_error_message(std::string_view error_message) {
  error_message_ = error_message;
}

}  // namespace citcpp
