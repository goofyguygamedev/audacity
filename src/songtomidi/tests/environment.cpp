/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/

#include "testing/environment.h"

#include "au3wrap/au3wrapmodule.h"

//! Au3WrapModule provides the au3 settings bridge (gPrefs), which creating an AU3 project needs
//! (ProjectRate reads the default rate), for the track reading test.
static muse::testing::SuiteEnvironment songtomidi_se
    = muse::testing::SuiteEnvironment()
      .setDependencyModules({ new au::au3::Au3WrapModule(), });
