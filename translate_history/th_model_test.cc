// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "translate_history/th_model.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "translate_history/th_model_loader.h"
#include "translate_history/th_model_observer.h"

namespace translate_history {
namespace {

// A registered observer is what makes the reentrancy check reachable: an empty
// list is iterated unchecked.
class StubObserver : public TH_ModelObserver {};

}  // namespace

// Waiters registered before the load run once the TH_ModelLoaded() observers
// have been notified, which is what lets a waiter mutate the model. Running
// them from inside that notification CHECK-fails - how VB-130454 crashed, back
// when API functions waited on the model as observers.
TEST(THModelTest, WaiterMayMutateTheModel) {
  // Outlives the model, whose destructor notifies observers_.
  StubObserver observer;
  // Not loaded through Load(), so no TH_Storage and no Profile is needed.
  TH_Model model(nullptr, /*session_only=*/false);
  model.AddObserver(&observer);
  model.WhenLoaded(base::BindOnce([](TH_Model* model) {
    model->Add(std::make_unique<TH_Node>("entry"), 0);
  }));

  model.LoadFinished(std::make_unique<TH_LoadDetails>(new NodeList()));

  ASSERT_TRUE(model.list());
  EXPECT_EQ(1u, model.list()->size());
}

// A waiter registered after the load runs at once.
TEST(THModelTest, WaiterAfterLoadRunsImmediately) {
  TH_Model model(nullptr, /*session_only=*/false);
  model.LoadFinished(std::make_unique<TH_LoadDetails>(new NodeList()));

  bool ran = false;
  model.WhenLoaded(
      base::BindOnce([](bool* ran, TH_Model* model) { *ran = true; }, &ran));
  EXPECT_TRUE(ran);
}

}  // namespace translate_history
