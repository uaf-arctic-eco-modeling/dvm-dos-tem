
.. # with overline, for parts
   * with overline, for chapters
   =, for sections
   -, for subsections
   ^, for subsubsections
   ", for paragraphs


########
Dev Info
########

This chapter should include all the useful information that you will need to
make contributions to the ``dvmdostem`` project.


************************
Testing
************************

The repository uses a Docker-backed test harness for local development and
continuous integration. The harness combines Python tests run by ``pytest``,
C++ tests run by GoogleTest, executable model workflows, and scientific output
evaluation. Documentation rendering does not execute model examples.

.. important:: 

  Model-level tests use the immutable Test-data bundle pinned in
  ``testing-data/bundle-lock.json``. Fetch and verify it with
  ``PYTHONPATH=pyddt/src python -m pyddt.util.test_data
  testing-data/bundle-lock.json``. The shared test commands perform this setup
  automatically in CI; documentation rendering does not execute model runs.


Test organization
=================

Every registered test has three independent labels:

* **Category** describes the purpose of the assertion:
  ``mechanical``, ``scientific-objective``, or ``scientific-subjective``.
* **Scope** describes the breadth of execution: ``unit``, ``component``,
  ``model``, or ``workflow``.
* **Size** describes approximate execution cost: ``fast``, ``medium``, or
  ``slow``. Size is currently advisory.

Named suites are views over the inventory and may overlap:

* ``mechanical`` checks operational contracts without judging scientific
  acceptability. It includes Python utility tests and C++ GoogleTests.
* ``integration`` runs executable multi-component or multi-stage workflows,
  such as restart and runnable-example scenarios.
* ``objective`` checks approved numerical expectations. Scenarios are added as
  expectation manifests become available.
* ``comparison`` produces reviewer-facing evidence for intentional scientific
  changes. It does not update approved expectations automatically.
* ``full`` runs all registered tests.

The category, scope, and size labels are independent from suite membership.
For example, a restart scenario can be both ``mechanical`` and
``integration`` while having ``mechanical`` category, ``workflow`` scope, and
``medium`` size.

Running the harness
===================

Start the development service, then run commands from the repository root:

.. code:: shell

   $ docker compose up -d dvmdostem-dev
   $ ./scripts/test.sh mechanical --size fast --size medium
   $ ./scripts/test.sh integration --size medium

The same commands are used by CI. Use ``--help`` for the complete interface.
Filters combine across axes with AND; repeating a filter within one axis means
OR:

.. code:: shell

   $ ./scripts/test.sh mechanical --category mechanical --size fast
   $ ./scripts/test.sh list mechanical --scope component --size fast

The ``list`` command shows the selected tests before execution. A selector
that matches no tests fails rather than silently succeeding. ``coverage`` is a
diagnostic command, not a suite; it runs the Python Mechanical tests under
coverage and writes ``coverage.txt`` and ``coverage.xml`` without enforcing a
percentage threshold.

Discovery and registration
==========================

The authoritative inventory is
``testing-data/test-inventory.json``. Each entry names a pytest file or an
external target and records its suites, category, scope, and size.

When adding tests:

1. Add focused Python tests to ``pyddt/tests/`` or add a GoogleTest to the C++
   test target.
2. Add one inventory entry for a new pytest file or external target. Tests
   added to an already registered pytest file do not need another entry.
3. Assign the test's suite membership and all three labels.
4. Run ``./scripts/test.sh list <suite>`` to verify discovery, then run the
   smallest applicable suite.

The ``pyddt/tests/conftest.py`` collection hook applies inventory labels to
pytest items. The root ``pytest.ini`` registers the marker names. C++ and other
non-Python targets are selected directly from the inventory by
``scripts/test_inventory.py``.

Test data and scientific checks
===============================

Small deterministic fixtures belong under ``pyddt/tests/fixtures/``. Model
workflows use immutable releases from
``uaf-arctic-eco-modeling/dvmdostem-test-data``. The
``testing-data/bundle-lock.json`` file pins the release URL, archive digest,
and size; it is the reproducibility boundary for model inputs.

Scientific-objective tests use expectation manifests to declare approved
values, selected outputs, tolerances, missing-value policy, provenance, and
owners. Scientific-subjective comparisons produce reviewable JSON, Markdown,
and plot artifacts; they do not change expectation manifests as a side effect.
See ``testing-data/README.md``, ``testing-data/expectation-manifest.md``, and
``testing-data/integration-scenarios.md`` for the detailed contracts.

Legacy doctests
===============

Do not add new tests under ``pyddt/tests/doctests/`` or depend on the retired
``testing-data/minimal`` and ``testing-data/standard`` directories. Retained
doctest files are historical archives. Migrate useful behavior to pytest,
GoogleTest, or an owned executable scenario and register the replacement in
the inventory.


Continuous Integration and Deployment
=======================================

Continuous integration and automated testing are managed through GitHub Actions
workflows located in ``.github/workflows/``.

The current setup is composed of reusable workflows and one unified test
workflow:

- **Build Images** (``build_images.yml``) ensures that the development image is
  available in GHCR or builds it when the content-hash cache misses. The hash
  includes the Dockerfile, dependency files, and host UID/GID.
- **Compile** (``compile.yml``) compiles the C++ ``dvmdostem`` binary inside
  ``dvmdostem-dev``. A source-hash cache avoids unnecessary recompilation, and
  the resulting ``dvmdostem-binary`` artifact is shared with the test jobs.
- **Test suites** (``test.yml``) ensures the image and compiled binary, starts
  ``dvmdostem-dev``, and runs the shared ``scripts/test.sh`` harness in
  separate Mechanical, Integration, and Scientific-objective jobs. The
  Integration job fetches and verifies the SHA-256-pinned test-data bundle
  before running. The Mechanical job also publishes non-blocking Python
  coverage evidence when available.
- **Release** (``release.yml``) calls ``test.yml`` first. After all required
  suites pass, it compiles and packages the binary, uploads the binary and
  checksum to the GitHub Release, and publishes versioned and ``latest``
  Docker images to GHCR.
- **Draft PDF** (``draft-joss-pdf.yml``) builds a JOSS manuscript PDF when
  files under ``joss-paper/`` change.

Branch Triggers and Automation
------------------------------

The workflows are triggered as follows:

- **Pull requests** targeting ``develop`` or ``master`` run ``test.yml``.
- **Pushes** to ``develop``, ``master``, or ``test-gh-actions`` run
  ``test.yml``.
- **Manual dispatch** and ``workflow_call`` are supported for the reusable
  image, compile, and test workflows.
- **Published GitHub Releases** trigger ``release.yml`` after the test suites
  complete successfully.
- **JOSS source changes** under ``joss-paper/`` trigger ``draft-joss-pdf.yml``.

The test harness supports Mechanical, Integration, Scientific-objective,
Scientific-subjective, and Full suites. The current ``test.yml`` workflow runs
Mechanical, Integration, and Scientific-objective jobs automatically.
Comparison and Full remain supported harness selections for local or explicitly
requested runs; they are not separate automatic jobs at present.

Detailed test labels, inventory registration, local commands, and bundle
contracts are documented in the Testing and Test Data section above.




Developing Test Data
====================

This section describes how to validate a change to the standard test-data
bundle against the consuming ``dvm-dos-tem`` repository before publishing a
new immutable release.

The two repositories have separate responsibilities:

* ``dvmdostem-test-data`` validates the archive format, metadata, provenance,
  digest, size, and file inventory.
* ``dvm-dos-tem`` validates that the model and its test scenarios can consume
  the bundle and produce the expected behavior.

A bundle should pass both sets of checks before it is published.

Prepare the candidate
---------------------

Work in a branch of the
``uaf-arctic-eco-modeling/dvmdostem-test-data`` repository. Published release
tags and assets are immutable; do not replace or overwrite an existing
release.

Create a deterministic candidate archive and metadata template from the
prepared source data:

.. code-block:: shell

   $ conda run --no-capture-output -n dvmdostem-test-data \
       python scripts/create_bundle.py data \
       /tmp/dvmdostem-bundle-v0.1.1 \
       --release-version v0.1.1 \
       --data-maintainer "Maintainer Name" \
       --scenario-id stage-run

Complete the generated provenance and redistribution records, then rebuild the
archive with ``--refresh``:

.. code-block:: shell

   $ conda run --no-capture-output -n dvmdostem-test-data \
       python scripts/create_bundle.py data \
       /tmp/dvmdostem-bundle-v0.1.1 \
       --release-version v0.1.1 \
       --data-maintainer "Maintainer Name" \
       --scenario-id stage-run \
       --refresh

Rename the completed metadata template to the required ``.metadata.json``
sidecar and validate the staged archive:

.. code-block:: shell

   $ conda run --no-capture-output -n dvmdostem-test-data \
       python scripts/validate_bundle.py \
       --require-public \
       /tmp/dvmdostem-bundle-v0.1.1

Run the data repository's tests before consuming the candidate:

.. code-block:: shell

   $ conda run --no-capture-output -n dvmdostem-test-data \
       python -m unittest discover -s tests -v

Test the candidate locally
--------------------------

Copy the candidate archive to an untracked path in the model repository. The
archive must be visible inside the development container; the repository is
normally mounted at ``/work``:

.. code-block:: shell

   $ mkdir -p .scratch
   $ cp /tmp/dvmdostem-bundle-v0.1.1/dvmdostem-standard-v0.1.1.tar.gz \
       .scratch/

Compute the exact digest and byte size:

.. code-block:: shell

   $ python - <<'PY'
   from pathlib import Path
   import hashlib

   path = Path(".scratch/dvmdostem-standard-v0.1.1.tar.gz")
   print("sha256:", hashlib.sha256(path.read_bytes()).hexdigest())
   print("size_bytes:", path.stat().st_size)
   PY

Temporarily update ``testing-data/bundle-lock.json`` with the candidate
release, archive name, digest, and size. During local development, use a
``file://`` URL that resolves inside Docker:

.. code-block:: json

   {
     "release": "v0.1.1",
     "asset_name": "dvmdostem-standard-v0.1.1.tar.gz",
     "url": "file:///work/.scratch/dvmdostem-standard-v0.1.1.tar.gz",
     "sha256": "<candidate digest>",
     "size_bytes": 123456
   }

The asset name and filename must agree. A candidate lock is intentionally
temporary; do not commit it as the repository's canonical lock until the
release has been published.

Start the development service and verify that the container can fetch and
extract the candidate:

.. code-block:: shell

   $ docker compose up -d dvmdostem-dev
   $ docker compose exec -T dvmdostem-dev \
       python -m pyddt.util.test_data \
       /work/testing-data/bundle-lock.json \
       --cache-dir /tmp/dvmdostem-test-data-candidate

Run the consumer integration suite from the repository root:

.. code-block:: shell

   $ ./scripts/test.sh integration --size medium

The test harness runs the selected tests inside Docker. Do not invoke
``scripts/test.sh`` from inside ``dvmdostem-dev`` because the script manages
its own Docker execution.

Evaluate scientific changes
---------------------------

Integration tests establish that the model can consume the candidate bundle
and complete its owned workflows. If the changed inputs are expected to alter
model outputs, also run the applicable Scientific-objective and comparison
checks.

An output change is not automatically acceptable because the test ran
successfully. Review the comparison artifacts with the responsible science
owner. Update approved expectations only through a separate reviewable change;
do not update expectations as a side effect of publishing the data bundle.

Publish and pin the release
---------------------------

After the candidate passes data-repository and consumer-repository review,
merge the data-repository pull request and publish a new GitHub release with
the archive and its metadata sidecar:

.. code-block:: shell

   $ gh release create v0.1.1 \
       --repo uaf-arctic-eco-modeling/dvmdostem-test-data \
       --title "Standard test-data bundle v0.1.1" \
       --notes-file release-notes.md \
       dvmdostem-standard-v0.1.1.tar.gz \
       dvmdostem-standard-v0.1.1.metadata.json

The release notes should record the asset digest, byte size, intended
scenarios, provenance summary, and redistribution status.

Then update the model repository's canonical
``testing-data/bundle-lock.json`` to use the published HTTPS asset URL and
exact digest and size. Update any active scenario documentation and scientific
expectation manifests that intentionally identify the old bundle. Finally,
rerun the relevant integration and scientific checks using the published
release.

Current harness limitation
--------------------------

The current tests resolve ``testing-data/bundle-lock.json`` directly. As a
result, candidate testing currently requires a temporary change to that file,
preferably in a disposable branch or worktree.

A future harness improvement could add a ``--bundle-lock`` option to
``scripts/test.sh`` and centralize lock selection through a pytest fixture.
That would allow candidate bundles to be tested without modifying the
canonical repository lock.

******************************
Languages, Software Structure
******************************

The core model (``dvmdostem``) is written in C++, while most of the supporting
tooling is written in Python. There are also an assortment of bash scripts, R
code, and IPython Notebooks floating around for various tasks.

The core code is compiled with a basic Makefile. This documentation is written 
in reStrutured Text and Sphinx and is also compiled with a Makefile.

***************************
Coding Conventions
***************************

Table? List? Subsections?

Here are some first things off the top of my head.

  * Indent with spaces, use 2 spaces for the tab width.
  * Aim for lines to be <80 chars long,
  * For Python write docstrings in ``numpydoc`` (Link?) format.
  * For C++ write comments in Doxygen format.
  * Favor verbose descriptive variable names.

For documentation (``*.rst`` and ``*.md`` files, ``docstring`` s, etc), please
hard wrap lines at 80 charachters before comitting. Many text editors have
settings or extensions that can help with this tedium. With VSCode, try the
Rewrap extension. For Sublime, try "Select -> Edit -> Wrap".

*************
Documentation
*************

There are several places that you will find information about ``dvmdostem``,
each with a different type of info:

 * README file(s) - overviews of a repository or project. Used as a rough 
   introduction, installation instructions and links to other resources.
 * This document (which is the formatted output of the ``.rst`` source files).
   The document is split into several chapters:

    - :ref:`"Model Overview"<model_overview:Structure>` - narrative, scientific
      description of the ``dvmdostem`` model.
    - :ref:`"Running"<Running_dvmdostem:Practical>`- info and examples for hands
      on use of the model.
    - :ref:`"Dev Info"<software_development_info:Documentation>` - (this
      chapter) which contains all the other programming, usage and workflow
      information for hands on work with the model.
    - Several other chapters, available in the table of contents.

   It is likely that you are reading this document where it has been published 
   online; if you build the documentation locally, then by default, the output
   ends up in ``docs_src/sphinx/build/html``.
 * Doxygen output. Similar to Sphinx, Doxygen is a documentation processing tool
   that scans source files and can create a variety of output formats. Doxygen
   for this project is configured to analyze the C++ source files and generate
   an interactive html page with detailed call graphs and text parsed from the
   C++ files.
 * The ``--help`` flag for ``dvmdostem`` and many of the scripts in the
   ``scripts/`` directory. This info is generally specific usage information for
   the given tool.
 * Comments in the code are helpful for implementation details.
 * Github wiki (hopefully deprecated soon). This may end up being a home for 
   assorted tutorials and examples.

In a perfect world most of the comments in the code will eventually be 
formatted in such a way that they can be picked up by tools such as Doxygen 
(for C++) and Sphinx (for Python). But because that is a work in progress it is
still helpful to browse the code especially for implementation details about 
the code.

We used the Github Wiki for several years, but we are trying to move away 
from it towards a more robust, fully featured platform that integrates better 
with CI/CD tooling. Github Wiki might be a good place to keep certain 
tutorial-like information.

To build the Sphinx documentation (this document) locally, then do the following:

.. code:: shell

    $ cd docs_src/sphinx
    $ make clean && make html

.. warning::

    Note that we need to set the ``PYTHONPATH`` in order for the ``qcal.py`` to
    be imported and documented during this build process. Not sure the best way
    /place to set this yet, so showing an example here:

    .. code:: shell

      $ make clean
      $ export PYTHONPATH="/work:/work/scripts:/work/scripts/util:/work/calibration:$PYTHONPATH" 
      $ make html


The resulting files are in the ``docs_src/sphinx/build/html`` directory and can
be viewed locally with a web browser.

To build the Doxygen documentation locally, then do the following:

.. code:: shell

    $ cd docs_src/doxygen
    $ doxygen

The resulting files are in the ``docs_src/doxygen/doxygen_build`` directory and 
can be viewed locally with a web browser.

Preview -> Editing -> Contributing
=======================================

Previewing
-----------

Here are the steps to preview documentation changes (perhaps made by someone
else) in your local environment. Assuming you have a development environment, a
cloned copy of the repo, and a "clean" working state:

 1. Checkout the branch you are interested in previewing. For example someone
    else has pushed to the ``upstream/<BRANCH-NAME>`` branch and you'd like to
    see what they have written or how it all looks: ``$ git remote update && git
    checkout <BRANCH-NAME>``.
  
 2. Clean the existing docs and build them: ``$ cd docs_src/sphinx && make clean
    && make html``

 3. Preview the results in your browser
    (``file:///path/to/your/repo/docs_src/sphinx/build/html``).

.. note:: 

  It is generally easiest to run the documentation build using the
  ``dvmdostem-dev`` Docker container so that the build environment (Sphinx
  version, etc) match the environment used to publish.


Editing
---------

The writing and editing process for the docuemtation ends up looking essentially
like the general coding or programing process:

 1. setup a development environment of your choice
 2. clone the repository to your development environment
 3. checkout a new or existing topic branc to work on
 4. edit the source files (``docs_src/sphinx/*.rst``)
 5. process the ``.rst`` files: ``cd docs_src/sphinx && make clean && make html``
 6. preview the results in your browser
 7. (``file:///path/to/your/repo/docs_src/sphinx/build/html``)
 8. commit your changes

For more details about the coding process see the `Workflow`_ section.


Contributing
------------

If you would like to contribute your edits use a Pull Request. 

To make a Pull Request, you must push your commits to Github (either your fork)
or the ``uaf-arctic-eco-modeling/dvm-dos-tem``, depending on your choice of
workflow and your status as a collaborator.


Publishing
-------------

Publishing (updating the live website at github.io) is reserved for the
maintainers, ``tcarman2`` and ``rarutter``.

In the current implementation with Sphinx (used to format this document), we
have a ``docs_src`` folder within which is a subdirectory for each documentation
tool (presently Doxygen and Sphinx). Each tool is setup to put its outputs in
its own directory. To publish outputs, the contents are copied to the ``docs/``
directory in the root of the repo and then pushed to the ``gh-pages`` branch of
the upstream repo. Pushing to the ``gh-pages`` branch leverages the free
publishing available from Github and is a simple way to make the documentation
publicly available. See the ``publish_github_pages.sh`` for more details.
Automated publishing (e.g. for each release) is still a work in progress. 

Currently the Sphinx documentation is designed to be published to Github
Pagesand the Doxygen documentation is only intended for local use.

Note about images
-------------------

Including images in documentation presents similar challenges for raw, 
rendered, and word processing systems. One choice is whether to embed the 
image directly or provide a link to it. And another choice has to do with how 
to version control the image and make it easy to update in the future.

The simplest solution is to simply not worry about it and commit the ``.png`` 
or ``.jpg`` files directly to the repo. This certainly works, but imagine a 
scenario where you need to update the image, say to fix a typo. If you were
the original creator, then you open the drawing file (e.g. Photoshop, Visio, 
Open Office Draw; whatever you used to create the image) edit the image, 
export it, move it into the documentation structure, overwriting the original, 
and commit the result to version control. This assumes that you have the 
original image. If you don’t (either because you lost it, or perhaps you were 
not the original creator, then you must completely redraw the image from 
scratch, which is ridiculous in many cases.

One way to solve this is to commit the original image file to version 
control (e.g. the ``.ps`` or ``.dwg`` file) alongside the exported image that
will be included in the documentation. This is essentially the same dilemma 
as with the raw → generated text documentation. However drawing files 
typically don’t read well with file diffs, so it is hard to tell what changed
with the images, making it important to have good commit messages and keep 
the exported files as well. And keeping all these binary files uses quite a 
bit more space than plain text files, so it is easy for the size of the 
repository to get out of control.

A novel solution that we discovered for this problem is to use linked 
Google Drawing documents roughly as follows:

 #. Make a Google Drawing and save it (with a name)
 #. Click the Share button
 #. Edit the preferences so that the drawing is viewable to anybody with 
    the link
 #. Under File menu select "Publish to Web"
 #. Select "Embed"
 #. Copy the embed link 
 #. Paste the link into the appropriate place in your document

For each type of document there might be a different way to render the link, 
and this may not be possible in all languages/environments. In the Github 
wiki, which uses, Markdown, including something like this will allow the 
image to render, directly from Google Docs when someone loads the page:

.. code:: html

   <!-- From Shared Drive > "Documentation Embed Images, dvmdostem-general-idea-science"-->
   <img src="https://docs.google.com/drawings/d/e/2PACX-1vT8BiV8S8_oCTOghlwsSkdyoxY7bm1sArD6y_JVx8PEBQF5OF3KYEonCH1v5T0bDbqsGw8zMDaZvoSh/pub?w=966&amp;h=519">

If the original Google Drawing is updated, then the drawing seen in the wiki 
will be updated too. Take caution with the permissions granted for editing 
on the original drawing!

.. warning::

   When you are editing an image that is embedded, the edits are automatically
   live on the published website! This is fine for quick edits such as fixing a
   typo, but for anything more substantial, it is recommended that you make a
   duplicate of the Google Drawing, edit the duplicate and then copy it back
   over the original. This will keep your edits from showing up on the live site
   until you are done with them!

.. warning:: 
   
   Source drawings for this document should probably be stored in the 
   Shared Google Drive so that they are not tied to an individual's account.

In Google Docs, there is a way to insert a Google Drawing from a menu: 
Insert > Drawing > From Drive.

With Sphinx, use the ``:raw:: html`` directive. The Sphinx documentation warns
against abusing the ``:raw::`` directive, so this might not be a good long 
term solution but it could be useful for creating a bunch of the drawings 
while they are in draft stages. 

We have not tested this approach with a system such as Doxygen but assume it 
should work. This solution is not perfect, downsides include:

 * Drawing is not strictly version controlled along with other content 
   (Google Drawings offers some version control but this would not be 
   linked to the ``dvmdostem`` git repository).
 * The end user must have web connectivity to see the drawings.


*******************************************
Version Control and Hosting
*******************************************

The primary reasons for using a version management system for  ``dvmdostem`` 
are:

 * To maintain a meaningful history of the codebase so that the provenance
   of the code is not in question.
 * To facilitate the addition or modification of code by many developers.
 * To maintain the ability to revert to or recover specific points in the 
   history of the codebase. This may be for the purpose of duplicating prior
   work, or to recover a lost behavior of the software, or both.

There are two (related) parts to fulfilling the above goals:

 * Making the commits (file diffs) easy to read and understand.
 * Having a strategy or pattern for bringing different lines of development
   together.

If the file diffs are unreadable or the lines of development are not brought 
together in an organized fashion, then the project history is harder to trust
which brings into question the provenance of the code, and makes it harder for
people to contribute.

This project is using Git for version control and Github for hosting. The
primary fork of the code (referred to as “upstream”) is currently hosted under
the uaf-arctic-eco-modeling organization, so the primary (upstream)
repository address is: https://uaf-arctic-eco-modeling.github.io/dvm-dos-tem.

.. note::
   * The Source Control Management (SCM) or Version Control software is 
     named ``git``.
   * ``git`` is really a general tool for managing a certain type of data 
     structure (Directed Acyclic Graph or DAG for the curious). As such, there 
     are many ways it can be used correctly and it is up to each group to find
     a pattern that works for the project.
   * Github is a website that uses git and provides web hosting as well as other 
     features such as access management, wikis, issue tracking, and support for 
     automated workflow and actions.

The ``dvmdostem`` code is open source and the repository is publicly available 
and can be cloned by any interested party. However write access to the 
upstream repository is only granted to trusted collaborators. We gladly 
accept contributions to the code via pull request from anyone, but the pull 
request will have to be merged by a collaborator with write access to the 
upstream repo. See the branching and workflow sections below for more details.
 



Branching Model
=================

The project uses a two-branch workflow based on two long-running branches:
``develop`` and ``master``, supplemented by topic branches and experiment
branches.

A generalized view of our branching model can be seen in the diagram:

.. raw:: html

    <!--From Google Drawing in
    Shared Drive > DVM-DOS-TEM Documentation > drawings > branching_model
    -->
    <!-- New version is stored in Google Drawings version history. Restore when 
    publishing! 
    -->
    <img src="https://docs.google.com/drawings/d/e/2PACX-1vRnnwNqLaMeWfcvUPI1BK47KVBAYJSGnOWoD_0fqoBwx27oRM1idQvZ0sS1Yaebr6bl7AcmNB1oAAjw/pub?w=960&amp;h=720">

The image shows two long-running branches (blue commits; ``develop``, yellow
commits; ``master``), three topic branches (green commits; ``issue-47``,
``modify-dvm``, and ``bugfix-4``) and three “experiment branches'' (gray
commits; ``exp-iem-0``, ``exp-akyrb-0``, ``exp-QCF-SA``). Two of the topic
branches have been merged to develop. One of the topic branches (``modify-dvm``)
will be merged in the future (dotted blue arrow). A user who clones the
repository will get the latest release snapshot of the code, which in this case
is ``v0.5.2``. If the user needs feature or fixes that are not yet in the latest
release they will need to wait for the next official release or checkout the
``develop`` branch. In general commits made on experiment branches (gray
commits) are not merged into the main development branches. These changes might
be to configuration files or experimental code that is not yet ready for
integration into the main development branches.

.. .. list-table::
..    :width: 100 px
..    :widths: 20 80
..    :header-rows: 1
..    :class: wrap-cells
.. * - Branch
..   - Purpose

* ``develop``: The primary integration branch for ongoing development. 
    All topic branches (features, bug fixes, enhancements) branch off
    ``develop`` and are merged back into ``develop`` via GitHub Pull Requests.
    It reflects the latest fully tested integration state.
* ``master``: The stable production release branch. Direct commits are disallowed.
    The ``master`` branch only receives merges from ``develop`` (via
    release Pull Requests) when cutting an official release. Every commit
    on ``master`` represents a release candidate or official release and is
    tagged with a version tag.

Branching and Integration Lifecycle
=======================================

1. **Topic branches**: When beginning work on a bugfix, feature, or
   refactoring, checkout a new topic branch from the latest
   ``upstream/develop`` (e.g., ``git checkout -b feature-foo upstream/develop``).
2. **Pull Requests**: Once changes are committed and validated locally, push
   the topic branch to GitHub and open a Pull Request targeting the
   ``develop`` branch. Automated GitHub Actions CI workflows (running smoke,
   Mechanical, and Integration tests) execute on the PR to ensure nothing is
   broken.
3. **Review and Merge**: Collaborators review and discuss the code on GitHub.
   Once approved and all CI checks are green, the PR is merged into
   ``develop``.
4. **Releases**: When accumulated changes on ``develop`` are ready for a
   release, a release branch is cut from ``develop`` to bump version numbers in
   ``conf.py`` and ``CITATION.cff`` and update ``changelog.txt``. A Pull
   Request is then opened from the release branch into ``master``. Automated
   CI verifies the PR, and once approved, it is merged into ``master``.
5. **Tagging and Release**: The merge commit on ``master`` is tagged with an
   annotated version tag (e.g., ``v0.8.5``). Publishing the release on GitHub
   triggers the automated release workflow (building release Docker images,
   compiling the binary, and attaching release assets) and mints a DOI on
   Zenodo.
6. **Back-merge**: The ``master`` branch is merged back into ``develop`` so
   that the version bump and release history are synchronized across both
   branches.
7. **Experiment branches**: Researchers may maintain experiment branches
   (e.g., ``exp-iem-0``, ``exp-akyrb-0``) to track specific simulation runs,
   custom configurations, or parameter sets.

Branch Protection Rules
=======================================

To protect the integrity of the codebase:

- The ``master`` branch is protected: direct pushes are disabled. Merges into
  ``master`` require a Pull Request, code review approval, and passing CI
  status checks.
- The ``develop`` branch is also protected: direct pushes are restricted.
  All contributions must be submitted via Pull Requests and pass automated CI
  checks before merging.

In the event that you need recent work from ``upstream/develop`` in order to
continue working on your topic branch, prefer rebasing your topic branch onto
``upstream/develop`` (``git pull --rebase upstream develop``) or merge only
when necessary to keep the commit history linear and clear.

.. _merge or rebase:
.. note:: 
    One problem with casually using merges in a workflow as opposed to using
    rebase is that the default merge messages can: 

     * Clutter the history.
     * Be very confusing if you end up changing a branch name at a later date.

    For instance if you have a long-running branch with a large feature you are
    working on and you need to get updates from upstream, if you choose to merge
    into your "long-running-branch": 

    .. code:: shell
        
        $ git checkout long-running-branch
        (long-running-branch)$ git pull upstream develop

    Then you will get a merge message by default that starts with something like this:

    .. code:: shell

        Merge branch 'develop' from github.com:uaf-arctic-eco-modeling/dvm-dos-tem into 'long-running-branch'

    All well and good, but later, once your work has evolved, you may decide to
    change the name of long-running-branch to something more relevant:

    .. code:: shell
        
        (long-running-branch)$ git checkout -b more-descriptive-name
        (more-descriptive-name)$ git branch -D long-running-branch

    While renaming the branch is not a problem in and of itself, the merge commit
    title will contain "...into 'long-running-branch'". The long- running-branch no
    longer exists! So the merge commit message will be confusing to anyone who was
    not involved with long-running-branch or forgot about it. Without good commit
    messages, it is harder to understand the history and without a good
    understanding of the history it is easy to lose control of the project. So
    please learn to use rebase and merge appropriately!


Workflow
=======================================

We are primarily using the “Centralized Workflow” described in the Git Book
`Distributed Workflows
<https://git-scm.com/book/en/v2/Distributed-Git-Distributed-Workflows>`_. We have
a number of trusted developers at collaborating institutions and we grant them
write (push) access to the upstream repository. With this model, each developer
can push directly from their local repository to the upstream repository -
developers do not need to maintain their personal forks on Github (but are free
to do so if they wish).

If you are not one of our trusted collaborators and have contributions to make,
then you will need to follow the Git Book “Integration Manager Workflow”. You
will simply fork the upstream repository on Github, clone to your computer and
push changes back to your fork. You can then make a pull request from your fork
into ``upstream/develop``.

When two or more developers want or need to work contemporaneously on a topic
branch, it is up to the developers to communicate and make sure that they do not
step on each other's toes. In practice this simply amounts to communicating with
other folks via email, the `Arctic Eco Modeling Slack`_, or `Github Issues`_ and
remembering to run ``git pull --rebase``. Using ``--rebase`` prevents
unnecessary merge commits that can make the history confusing and harder to
trust. 

.. _What not to track:
.. note::
    A big part of maintaining a low friction workflow revolves around
    understanding what types of files or information should not be included in
    version control and figuring out how to exclude these files. The general
    idea is that you don't want to keep generated files (e.g.: ``*.o``, or
    Doxygen output), but you do want to track code that can generate certain
    outputs. If you need the outputs, then you run the generating code to
    produce it. The general rule is don’t track files that you can generate,
    track the code to generate them.


.. _Personal settings:
.. note::
    Another common sticking point is figuring out how to track host specific
    settings, such as specific environment variables, build settings, or the
    project settings files generated by many IDEs. You may need to devise your
    own way to track these settings locally on an individual developer or
    workstation level without pushing them to the central shared repository.


.. _git stash:
.. note::
    Learn to use ``git-stash``, it is very handy for setting aside work before 
    pulling or rebasing from upstream so as to prevent unnecessary merge 
    commits!


.. _git pull with rebase:
.. note:: 

    See the following helpful discussions:
     
     * https://stackoverflow.com/questions/13193787/why-would-i-want-to-do-git-rebase
     * https://blog.sourcetreeapp.com/2012/08/21/merge-or-rebase/


Releases and Version Numbering
=======================================

We use the "Releases" feature of GitHub to package and distribute official
versions of ``dvmdostem``. Releases are cut from the ``master`` branch after
merging completed and tested changes from ``develop`` via a release Pull
Request.

As described in the ``HOWTO_RELEASE.md`` document in the repo, the project uses
a three part version number: ``vMAJOR.MINOR.PATCH``.

We use the following rules for incrementing the version number:
 * The PATCH number (farthest right) will be incremented for changes 
   that do not affect the general scientific concepts in the 
   software.
 * The MINOR number (middle) will be updated when changes have been made 
   to science concepts, major implementation changes for scientific aspects 
   of the code calibration numbers are updated, or large new features are added.
 * The MAJOR (left) number will be updated for major milestones. This will
   likely be points where the model is run for "production" or major testing and
   validation steps are completed and documented.

This project is not using traditional `Semantic Versioning`_, however we have
borrowed some concepts.

Until the project reaches ``v1.0.0``, we will not make any guarantees about
backwards compatibility. Once the project reaches ``v1.0.0``, we may decide to
handle the rules for incrementing version numbers differently.

Releases are prepared by maintainers following the step-by-step instructions in
``HOWTO_RELEASE.md``. When a release is published on GitHub:

  - The automated release workflow (``.github/workflows/release.yml``) executes
    test suites, compiles the standalone binary, uploads release tarballs and
    checksums as GitHub Release assets, and builds/pushes release Docker images to
    GitHub Container Registry (GHCR) tagged with the version and ``latest``.
  - Zenodo automatically archives the release and mints a permanent DOI.
  - Documentation is published to GitHub Pages using ``publish_github_pages.sh``.

Published releases are visible at:
https://github.com/uaf-arctic-eco-modeling/dvm-dos-tem/releases

Keeping your repo up to date with ``upstream``
==================================================

See the :ref:`"Command Cheat Sheet"<staying_udpated>`.

.. note::

  A common developer issue is that you may have installed custom libraries that
  are not available yet inside the ``dvmdostem`` Docker image. When you shutdown
  your Docker containers, then any custom libraries you have installed will be
  lost. When you start your containers again, you will have to re-install these
  libraries. This can be somewhat tedious. One solution for this is that you
  keep a custom requirements file and ask pip to install packages from that when
  you start up your Docker containers. For example if you need the Python
  package ``BeautifulSoup``, and ``PyDemux`` (don't ask why) you might make a
  file in your repository ``requirements_custom.txt`` with the following lines:

  .. code::

    BeautifulSoup==4.8.1
    PyDemux=1.0

  And then when you start up your Docker container, you can run the following to
  install your custom packages:

  .. code::

    develop@263004fd19aa:/work$ pip install -r requirements_custom.txt

  Your ``requirements_custom.txt`` should not be tracked with Git. If you have
  further customizations beyond this there is likely a way to inject your
  specific environment needs into the Docker container using custom ``.bashrc``
  files or the docker compose ``.env`` file or some combination thereof.



.. note::

  A common issue that comes up when you have multiple branches that you are
  working on is that you checkout a different branch and try to run something in
  your docker container and it fails because a library is not installed. For
  example:

  .. code::

    docker compose exec dvmdostem-dev bokeh serve scripts/bk_timeslider.py --port 7001
    2023-02-09 23:16:41,834 Starting Bokeh server version 2.4.2 (running on Tornado 6.2)
    2023-02-09 23:16:41,835 User authentication hooks NOT provided (default user enabled)
    2023-02-09 23:16:41,838 Bokeh app running at: http://localhost:7001/bk_timeslider
    2023-02-09 23:16:41,838 Starting Bokeh server with process id: 5351
    2023-02-09 23:16:48,986 Error running application handler <bokeh.application.handlers.script.ScriptHandler object at 0x7fdd8517b910>: No module named 'xarray'
    File 'bk_timeslider.py', line 7, in <module>:
    import xarray as xr Traceback (most recent call last):
      File "/home/develop/.pyenv/versions/3.8.6/lib/python3.8/site-packages/bokeh/application/handlers/code_runner.py", line 231, in run
        exec(self._code, module.__dict__)
      File "/work/scripts/bk_timeslider.py", line 7, in <module>
        import xarray as xr
    ModuleNotFoundError: No module named 'xarray'

  This happens when one of the branches introduces a library requirement that is
  not yet in the upstream codebase. Ideally the library has been added to the
  requirements file, but this is an easy step to forget. If the library is in
  the requirements file, then all you usually need to do is ask pip to install
  everything again:

  .. code::

    develop@a2d3e3cb5a55:/work$ pip install --upgrade -r requirements_general_dev.txt

  If the offending library is not yet in the requirements file, then it is
  usually a good idea to add it and make a commit first. 


*******************************
Setting up a dev environment
*******************************

There are many paths to setting up a development environment and the specific
path you choose will depend on your experience and needs. Over the years we have
tried all of the following:

 * Local installation.
 * Hand managed Virtual Box VM.
 * Vagrant managed VM.
 * Docker container stack.

The current (2025) preference is generally for the Docker container stack,
although on some systems a local installation may be preferable.

Setting up with Vagrant
=======================================
  
The Vagrant approach is not actively maintained, but there are some legacy files
in the `virtualmachines/` directory that would be a start. 

Setting up with Docker
=======================================

See the quick start instructions on the main `README
<https://github.com/uaf-arctic-eco-modeling/dvm-dos-tem?tab=readme-ov-file#>`_. 
For a more comprehensive walkthrough, see the :ref:`Basic Model Setup and
Run <examples_and_tutorials/basic_model_run:Basic Model Setup and Run>` page.

Setting up with Ubuntu
=======================================

We don't maintain explicit documentation for this, however the Docker stack is 
built using an Ubuntu base image, so it would be easy to simply use the 
Dockerfile for a guide to setting up an installation directly on an Ubuntu host.

.. _Arctic Eco Modeling Slack: https://arctic-eco-modeling.slack.com
.. _Github Issues: https://github.com/uaf-arctic-eco-modeling/dvm-dos-tem/issues
.. _Semantic Versioning: https://semver.org

*********************
Debugging strategies
*********************

For problems with running `dvmdostem` itself, the first thing to do is generally
run with a higher log level. This is available as a command line flag with both
long and short forms (``--log-level``, ``-l``).

You will imediately notice that with the more verbose levels the amount of stuff
printed to your console will be overwhelming and likely saturate your scrollback
buffer, making it impossible to read messages from the beginning of the run,
which is where you usually want to look to diagnose initialization errors. One
trick to overcome this is to redirect the standard output (``stdout``, ``1``)
and standard error (``stderr``, ``2``) streams to a file which you can search
thru post-hoc using ``less`` or a text editor. For example:

.. code:: shell

    $ dvmdostem --log-level debug > MY_OUTPUT.txt 2>&1

Nothing will be output to your console and you should have a file that you 
can search through when the run is done. See the ``tee`` command if you want to 
see the output on your console as well as save it to a file.

