/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include <functional>
#include <vector>

#include <QVariantList>

class QTimer;

#include "effects/builtin/qml/Audacity/BuiltinEffects/builtineffectmodel.h"

namespace au::effects {
//! daw/main: a view model for effects whose UI is a row of knobs (plus, optionally, a choice).
//! Subclasses describe their parameters in makeParams(); KnobsEffectPanel.qml draws them.
class KnobEffectViewModel : public BuiltinEffectModel
{
    Q_OBJECT
    Q_PROPERTY(QVariantList params READ params NOTIFY paramsChanged FINAL)
    Q_PROPERTY(QVariantList choices READ choices NOTIFY paramsChanged FINAL)
    Q_PROPERTY(int choice READ choice NOTIFY paramsChanged FINAL)
    Q_PROPERTY(QString choiceTitle READ choiceTitle NOTIFY paramsChanged FINAL)
    Q_PROPERTY(QString toggleTitle READ toggleTitle NOTIFY paramsChanged FINAL)
    Q_PROPERTY(bool toggle READ toggle NOTIFY paramsChanged FINAL)

    // Live values from the audio thread (effects whose instance has an EffectMonitor).
    Q_PROPERTY(bool live READ live NOTIFY liveChanged FINAL)
    Q_PROPERTY(double liveLevel READ liveLevel NOTIFY liveChanged FINAL)
    Q_PROPERTY(double liveValue READ liveValue NOTIFY liveChanged FINAL)
    Q_PROPERTY(double liveExtra READ liveExtra NOTIFY liveChanged FINAL)

public:
    KnobEffectViewModel(QObject* parent, int instanceId);

    QVariantList params() const;
    QVariantList choices() const;
    int choice() const;
    QString choiceTitle() const;
    QString toggleTitle() const;
    bool toggle() const;

    bool live() const { return m_live; }
    double liveLevel() const { return m_liveLevel; }
    double liveValue() const { return m_liveValue; }
    double liveExtra() const { return m_liveExtra; }

    Q_INVOKABLE void setParam(const QString& key, double value);
    Q_INVOKABLE void setChoice(int index);
    Q_INVOKABLE void setToggle(bool on);

signals:
    void paramsChanged();
    void liveChanged();

protected:
    using Setter = std::function<void (EffectSettings&, double)>;

    struct Param {
        QString key;
        QString title;
        QString unit;
        double value = 0.0;
        double min = 0.0;
        double max = 1.0;
        double step = 1.0;
        Setter setter;
        double middle = 0.0;    // knob value at 12 o'clock; 0 = linear knob
    };

    struct Choice {
        QString title;          // empty = no choice control
        QStringList options;
        int current = 0;
        std::function<void(EffectSettings&, int)> setter;
    };

    struct Toggle {
        QString title;          // empty = no toggle control
        bool on = false;
        std::function<void(EffectSettings&, bool)> setter;
    };

    virtual std::vector<Param> makeParams() = 0;
    //! Implemented as `modifySettings<TheSettings>(modifier)`: the template needs the settings type.
    virtual void applyModifier(const std::function<void(EffectSettings&)>& modifier) = 0;
    virtual Choice makeChoice() { return {}; }
    virtual Toggle makeToggle() { return {}; }

    //! Override with readMonitorOf<TheEffect>(...) to get live values (polled ~30 times a second).
    virtual bool readMonitor(float& level, float& value, unsigned& updates) const
    {
        (void)level;
        (void)value;
        (void)updates;
        return false;
    }

    template<typename EffectT>
    bool readMonitorOf(float& level, float& value, unsigned& updates) const
    {
        const auto inst = std::dynamic_pointer_cast<typename EffectT::Instance>(instancesRegister()->instanceById(m_instanceId));
        if (!inst) {
            return false;
        }
        const auto& m = inst->monitor();
        level = m.level.load(std::memory_order_relaxed);
        value = m.value.load(std::memory_order_relaxed);
        updates = m.updates.load(std::memory_order_relaxed);
        m_readExtra = m.extra.load(std::memory_order_relaxed);
        return true;
    }

private:
    void doReload() override;
    void pollMonitor();

    QVariantList m_params;
    std::vector<Setter> m_setters;
    QStringList m_keys;
    Choice m_choice;
    Toggle m_toggle;

    QTimer* m_pollTimer = nullptr;
    unsigned m_lastUpdates = 0;
    int m_idleTicks = 0;
    bool m_live = false;
    double m_liveLevel = 0.0;
    double m_liveValue = 0.0;
    double m_liveExtra = 0.0;

protected:
    mutable float m_readExtra = 0.0f;   // filled by readMonitorOf
};
}
