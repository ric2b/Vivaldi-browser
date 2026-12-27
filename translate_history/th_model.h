// Copyright (c) 2021 Vivaldi Technologies AS. All rights reserved

#ifndef TRANSLATE_HISTORY_TH_MODEL_H_
#define TRANSLATE_HISTORY_TH_MODEL_H_

#include <memory>
#include <vector>

#include "base/functional/callback.h"
#include "base/observer_list.h"
#include "components/keyed_service/core/keyed_service.h"
#include "translate_history/th_node.h"

namespace content {
class BrowserContext;
}

namespace translate_history {
class TH_LoadDetails;
class TH_ModelObserver;
class TH_Storage;
}  // namespace translate_history

namespace translate_history {

class TH_Model : public KeyedService {
 public:
#if !BUILDFLAG(IS_IOS)
  TH_Model(content::BrowserContext* context, bool session_only);
#else
  TH_Model(bool session_only);
#endif
  ~TH_Model() override;
  TH_Model(const TH_Model&) = delete;
  TH_Model& operator=(const TH_Model&) = delete;

  virtual void Load();
  bool Save();
  void LoadFinished(std::unique_ptr<TH_LoadDetails> details);

  NodeList* list() { return list_.get(); }
  bool loaded() const { return loaded_; }
  bool session_only() const { return session_only_; }
  base::WeakPtr<TH_Model> AsWeakPtr() { return weak_factory_.GetWeakPtr(); }

  virtual void AddObserver(TH_ModelObserver* observer);
  virtual void RemoveObserver(TH_ModelObserver* observer);

  // Runs |callback| when the model has loaded, right away if it already has.
  // Waiters run after the TH_ModelLoaded() observers have been notified, so a
  // waiter may call Add(), Move(), Remove() or Reset(). Prefer this to
  // observing the model (VB-130454).
  void WhenLoaded(base::OnceCallback<void(TH_Model*)> callback);

  const TH_Node* GetByContent(TH_Node* candidate);
  int GetIndex(const std::string& id);

  bool Add(std::unique_ptr<TH_Node> node, int index);
  bool Move(const std::string& id, int index);
  bool Remove(const std::vector<std::string>& ids);
  void Reset(double ms_since_epoch);

 private:
  std::unique_ptr<TH_LoadDetails> CreateLoadDetails();

  std::unique_ptr<NodeList> list_;
#if !BUILDFLAG(IS_IOS)
  const raw_ptr<content::BrowserContext> context_;
#endif
  std::unique_ptr<TH_Storage> store_;
  base::ObserverList<TH_ModelObserver> observers_;
  std::vector<base::OnceCallback<void(TH_Model*)>> load_waiters_;
  bool loaded_ = false;
  bool session_only_;
  base::WeakPtrFactory<TH_Model> weak_factory_{this};
};

}  // namespace translate_history

#endif  //  TRANSLATE_HISTORY_TH_MODEL_H_
