// Asset-free SDK consumer probe. Uses the ordinary Horizon entry point and
// whole-archive runtime/plugin link; does not initialize a guest or GPU.
#include <memory>
#include <rex/logging.h>
#include <rex/ui/windowed_app.h>

namespace {
class RuntimeLinkProbe final : public rex::ui::WindowedApp {
public:
    explicit RuntimeLinkProbe(rex::ui::WindowedAppContext& context)
        : WindowedApp(context, "me-runtime-link-probe") {}

    bool OnInitialize() override {
        REXLOG_INFO("ME runtime probe: entered WindowedApp::OnInitialize");
        // Use the production shutdown path, not return to hbloader with SDK
        // background threads still running.
        app_context().RequestDeferredQuit();
        return true;
    }

protected:
    void OnDestroy() override {
        REXLOG_INFO("ME runtime probe: OnDestroy reached");
        rex::FlushLogging();
    }
};

std::unique_ptr<rex::ui::WindowedApp> CreateProbe(rex::ui::WindowedAppContext& context) {
    return std::make_unique<RuntimeLinkProbe>(context);
}
} // namespace

REX_DEFINE_APP(me_runtime_link_probe, CreateProbe)
