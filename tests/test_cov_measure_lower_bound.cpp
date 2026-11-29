#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include <doctest.h>

#include <citcpp/citcpp.hpp>

namespace {

// Three parameters A (3 values), B (3 values) and C (2 values), constrained
// by A = a0 => B != b0 and C = c1 => A != a1, so that
//   (A, B): 9 - 1 = 8 valid pairs,
//   (A, C): 6 - 1 = 5 valid pairs,
//   (B, C): 6 valid pairs,
//   (A, B, C): 18 - 2 - 3 = 13 valid triples.
citcpp::model create_constrained_model(bool with_constraints) {
  using namespace citcpp;

  model model;
  model.add_parameter(parameter()
                          .type(parameter_type::ENUM)
                          .name("A")
                          .values({{"a0"}, {"a1"}, {"a2"}}));
  model.add_parameter(parameter()
                          .type(parameter_type::ENUM)
                          .name("B")
                          .values({{"b0"}, {"b1"}, {"b2"}}));
  model.add_parameter(parameter()
                          .type(parameter_type::ENUM)
                          .name("C")
                          .values({{"c0"}, {"c1"}}));

  if (with_constraints) {
    model.add_constraint(std::make_shared<implication>(
        std::make_shared<enum_proposition>(parameter_reference("A"),
                                           relational_operator::EQ, "a0"),
        std::make_shared<enum_proposition>(parameter_reference("B"),
                                           relational_operator::NEQ, "b0")));
    model.add_constraint(std::make_shared<implication>(
        std::make_shared<enum_proposition>(parameter_reference("C"),
                                           relational_operator::EQ, "c1"),
        std::make_shared<enum_proposition>(parameter_reference("A"),
                                           relational_operator::NEQ, "a1")));
  }

  return model;
}

citcpp::relation create_relation(const citcpp::model& model,
                                 std::string_view name,
                                 std::vector<std::string> param_names,
                                 unsigned int interaction_strength) {
  using namespace citcpp;

  relation rel;
  rel.set_name(name);
  for (const auto& param_name : param_names) {
    for (const auto& param : model.get_parameters()) {
      if (param_name == param.get_name()) {
        rel.add_parameter(param);
      }
    }
  }
  rel.set_interaction_strength(interaction_strength);

  return rel;
}

// A test set of one test (a2, b1, c0), so that the validity of most tuples is
// decided by the constraint handler.
citcpp::test_set create_single_test(const citcpp::model& model) {
  citcpp::test_set tests;
  for (const auto& param : model.get_parameters()) {
    tests.add_parameter(param);
  }
  tests.get_list_of_tests().push_back({2, 1, 0});

  return tests;
}

citcpp::covm_exec_result run_covm(const citcpp::model& model,
                                  const citcpp::test_set& tests, int t) {
  using namespace citcpp;

  std::unique_ptr<covm_exec_handle> handle =
      measure_coverage(model, tests, t, coverage_measurement_config());
  auto f = handle->get_coverage_measurement();
  covm_exec_result result(f.get());
  CHECK(result.get_result_code() ==
        covm_exec_result::covm_result_code::COVERAGE_MEASUREMENT_COMPLETED);

  return result;
}

}  // namespace

TEST_CASE("covm, lower bound of the number of tests, unconstrained") {
  using namespace citcpp;

  const model model{create_constrained_model(false)};
  const test_set tests{create_single_test(model)};

  const covm_exec_result t2 = run_covm(model, tests, 2);
  CHECK(t2.get_result().at("").get_lower_bound_number_of_tests() == 9);
  CHECK(t2.get_lower_bound_number_of_tests() == 9);

  const covm_exec_result t3 = run_covm(model, tests, 3);
  CHECK(t3.get_lower_bound_number_of_tests() == 18);
}

TEST_CASE("covm, lower bound of the number of tests, constrained") {
  using namespace citcpp;

  const model model{create_constrained_model(true)};
  const test_set tests{create_single_test(model)};

  const covm_exec_result t1 = run_covm(model, tests, 1);
  CHECK(t1.get_lower_bound_number_of_tests() == 3);

  const covm_exec_result t2 = run_covm(model, tests, 2);
  CHECK(t2.get_result().at("").get_lower_bound_number_of_tests() == 8);
  CHECK(t2.get_lower_bound_number_of_tests() == 8);

  const covm_exec_result t3 = run_covm(model, tests, 3);
  CHECK(t3.get_lower_bound_number_of_tests() == 13);
}

TEST_CASE("covm, lower bound of the number of tests, relations") {
  using namespace citcpp;

  model model{create_constrained_model(true)};
  model.add_relation(create_relation(model, "R1", {"A", "C"}, 2));
  model.add_relation(create_relation(model, "R2", {"B", "C"}, 2));
  model.add_relation(create_relation(model, "R3", {"A", "B", "C"}, 3));
  const test_set tests{create_single_test(model)};

  const covm_exec_result result = run_covm(model, tests, -1);
  CHECK(result.get_result().at("R1").get_lower_bound_number_of_tests() == 5);
  CHECK(result.get_result().at("R2").get_lower_bound_number_of_tests() == 6);
  CHECK(result.get_result().at("R3").get_lower_bound_number_of_tests() == 13);
  CHECK(result.get_lower_bound_number_of_tests() == 13);
}
