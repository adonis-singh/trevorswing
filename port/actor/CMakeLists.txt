target_sources(msm2port PRIVATE lifecycle.cpp storage.cpp scene.cpp uid.cpp resources.cpp resource_lifecycle.cpp resource_loading.cpp resource_completion.cpp references.cpp components.cpp types.cpp model_resources.cpp gpu_resources.cpp gpu_allocation.cpp)
target_sources(msm2port PRIVATE resource_queue.cpp)
target_sources(msm2port PRIVATE resource_request.cpp asset_io.cpp asset_managers.cpp)
target_sources(msm2port PRIVATE gpu_owner.cpp)
target_sources(msm2port PRIVATE gpu_factory.cpp)

target_sources(msm2port PRIVATE model_defaults.cpp)
target_sources(msm2port PRIVATE asset_startup.cpp asset_frame.cpp)
