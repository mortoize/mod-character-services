# Fork validation

The `Playerbots companion build` workflow checks out the exact Character Services
candidate and the two public companion commits recorded in `ci/sources.lock.json`.
It uses the **mortoize/azerothcore-wotlk** Playerbots core fork, which provides the
personal gossip-body API required by the service review panels. The legacy
upstream reusable vanilla-core build has been replaced. A missing or unpublished
pin fails checkout; the workflow never falls back to another branch or core.

Character Services includes no Dungeon Master or FastForward dependency. Neither
module is checked out by this workflow. Playerbots is pinned alongside its core
so that this module is compiled in the intended companion environment without
requiring deployment-repository credentials.

The workflow runs on pushes to `master`, `main` and `feature/service-menu`, and
supports manual dispatch. Like the companion FastForward workflow, it uses
Ubuntu 26.04 and Clang, static scripts/modules and `BUILD_TESTING=ON`. Its package
installation affects only the ephemeral GitHub runner. It builds the server and
the registered tests, runs the integrated CTest target, then checks the GoogleTest
XML against the eight test names in `tests/CharacterServicePolicyTest.cpp`.
Missing, duplicate, skipped, disabled, failed or errored Character Services tests
fail the job; a successful compile alone cannot satisfy this gate. When the test
suite grows, update the explicit expected count in the workflow in the same change.

Source pins, configure/build logs, GoogleTest XML, CTest JUnit XML and the CTest log
are retained as artifacts for 14 days. The compiler cache is a build optimization;
its content does not replace compilation, test execution or XML validation.

This workflow validates compilation and policy tests. It does not claim that
database imports, live payment/rollback scenarios, client gossip rendering or
character-selection conversions ran on GitHub. Those belong to the separate local
fixture and client validation. The workflow does not publish an image, deploy a
server or access the Monster stack.

When a companion changes, publish its reviewed commit first, update the exact pin
and rerun the workflow. The deployment lock is maintained separately after the
complete selected-module image and runtime validation. A green run for old pins
does not validate a new dependency set.
