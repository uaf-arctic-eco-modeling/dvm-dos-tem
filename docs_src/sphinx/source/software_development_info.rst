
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

.. important:: 

  Model-level tests use the immutable Test-data bundle pinned in
  ``testing-data/bundle-lock.json``. Fetch and verify it with
  ``PYTHONPATH=pyddt/src python -m pyddt.util.test_data
  testing-data/bundle-lock.json``. The shared test commands perform this setup
  automatically in CI; documentation rendering does not execute model runs.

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

=====================================
Preview -> Editing -> Contributing
=====================================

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

==============
Publishing
==============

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

==================
Note about images
==================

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


*****************************
Version Management
*****************************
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

===========================
Version Control and Hosting
===========================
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
 


==================
Branching Model
==================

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
-----------------------------------

1. **Topic branches**: When beginning work on a bugfix, feature, or
   refactoring, checkout a new topic branch from the latest
   ``upstream/develop`` (e.g., ``git checkout -b feature-foo upstream/develop``).
2. **Pull Requests**: Once changes are committed and validated locally, push
   the topic branch to GitHub and open a Pull Request targeting the
   ``develop`` branch. Automated GitHub Actions CI workflows (running smoke
   tests and doctests) execute on the PR to ensure nothing is broken.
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
-----------------------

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


===========
Workflow
===========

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


================================
Releases and Version Numbering
================================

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

================================================
Keeping your repo up to date with ``upstream``
================================================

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
Testing and Deployment
*******************************

Continuous integration and automated testing are managed through GitHub Actions
workflows located in ``.github/workflows/``.

=====================================
Continuous Integration and Deployment
=====================================

The project uses a composable, multi-job GitHub Actions CI/CD setup:

- **Build Images** (``build_images.yml``): Manages development container
  images. To avoid slow rebuilds on every run, images are cached in GitHub
  Container Registry (GHCR) and keyed by a content hash of files affecting
  the image (``Dockerfile``, requirements files, host UID/GID) using the
  ``scripts/ci/ensure-dev-image.sh`` script.
- **Compile** (``compile.yml``): Compiles the C++ model binary (``dvmdostem``)
  inside the development container. It caches the binary by source file hash
  and publishes it as a workflow artifact named ``dvmdostem-binary``.
- **Smoke Test** (``smoke_test.yml``): Downloads the compiled binary and dev
  container, starts the container via Docker Compose, runs ``dvmdostem``
  against demo data, and verifies model completion and output generation.
- **Python utility tests** (``doctests.yml``): Executes the focused pytest
  utility tests inside the running container. The workflow name is retained
  for compatibility while the legacy markdown doctest runner is retired.
- **Release** (``release.yml``): Triggered automatically when a GitHub Release
  is published (or via manual workflow dispatch). Runs test suites, builds
  and packages the binary into release tarballs with SHA256 checksums,
  uploads the assets to the GitHub Release, and tags/pushes release Docker
  images to GHCR (tagged with the version and ``latest``).
- **Draft PDF** (``draft-joss-pdf.yml``): Compiles draft paper PDFs for JOSS
  manuscript submissions when paper sources change.

Branch Triggers and Automation
------------------------------

CI workflows run automatically on:

- **Pull Requests targeting ``develop``**: Every PR from a topic branch
  triggers smoke tests and doctests to verify changes before merging.
- **Pull Requests targeting ``master``**: Release candidate PRs from
  ``develop`` (or release branches) run the full test suite to guarantee
  stability before a release is merged.
- **Pushes to ``develop`` and ``master``**: Verifies the integrated post-merge
  state on both branches.
- **Release Publication**: Triggers the release workflow to publish release
  Docker images and release binaries.

=======
Testing
=======

The required test workflow is organized into Mechanical, Integration,
Scientific-objective, and Scientific-subjective tiers. Python utility behavior
is tested with pytest; model-level scenarios run through the shared
Docker-backed harness. The authoritative model inputs come from the immutable,
SHA-256-pinned bundle described in ``testing-data/bundle-lock.json``.

Run the required local checks from the repository root:

.. code:: shell

    $ ./scripts/test.sh mechanical
    $ ./scripts/test.sh integration

The same commands run in CI inside ``dvmdostem-dev``. Use
``./scripts/test.sh coverage`` for the non-blocking focused coverage report.
Documentation rendering does not execute model examples; executable examples
belong in owned integration scenarios instead.

The following legacy doctest notes are retained only as historical context and
are not part of required CI validation:

.. warning::

    Do not add new tests under ``pyddt/tests/doctests/`` or rely on the old
    in-repository test-data paths. Migrate behavior to pytest or an owned
    integration scenario.

Testing was previously implemented for some of the Python scripts in the
``pyddt/`` directory using the Python ``doctest`` module. The style and
structure of tests reflects the challenges we have had getting testing
integrated into this project. The ``doctest`` module has a nice feature that
allows tests to be written in a literate fashion with much explanatory text.
This allows us to hit several goals with one set of testing material:
 
 - explanations and examples of code/script usage; 
 - testing across a wide range of encapsulation; for example some of the tests
   are very granular unit tests of single functions in the script files, while
   others test comprehensive behavior of entire modules and command line
   interfaces;
 - basic regression testing.

There are two primary places that the ``doctests`` will show up:
 
 #. In the ``__docstring__`` of a given Python script or function.
 #. In a standalone markdown (.md) or reStructuredText (.rst) file with
    specially formatted test code.

The tests that are in the docstrings of a given file or function should be very
narrow in their scope and should only check the functionality of that specific
function, independent from everything else, whereas tests in a standalone file
can be much broader and more flexible in their design - i.e. module level tests. 

At present we have had much more luck writing the broader tests (that also serve
as examples of usage) in stand alone files named with the following pattern:
``pyddt/tests/doctests/doctests_*[.md | .rst]``. The files are markdown or
reStructuredText formatted with embedded code that is executed by the
``doctest`` module. The execution context and other ``doctest`` particulars are
described here:
https://docs.python.org/3/library/doctest.html#what-s-the-execution-context

To run the tests that are in ``__docstring__`` s of a function or file:

.. code:: shell

    $ python -m doctest pyddt/src/pyddt/util/param.py   # <-- script name!

.. warning::
  
    Note that for the most part the inline docstring tests are broken!! All the
    recent work has been on the stand alone test files. So for now please focus
    on running the stand alone test files.

To run the tests that are in an independent file, there are two options:

#. Run the tests using the ``doctest`` module directly on the file.
#. Run the tests using ``pytest`` which has built in support for running
   ``doctest`` tests.

One advantage to using ``pytest`` is that it can automatically find all the
``doctest`` files in a given directory and run them all in one command. This is
very convenient for running all the tests at once. This can also be achieved 
for the ``doctest`` module directly using a loop, as shown below. ``pytest``
can also be controlled with command line flags to selectively run certain tests
or control verbosity, etc. See the ``pytest`` documentation for more details:
https://docs.pytest.org/en/7.1.x/.

.. note::

    The tests all assume that they will be run in the context of the project's 
    Docker container or a development environment where the necessary
    dependencies are installed and the paths to the demo and testing data match 
    those in the Docker container.


To run the tests using ``pytest``:

.. code:: shell

    $ pytest --doctest-glob "doctests_*" pyddt/tests/doctests/pytest 

To run the tests using the ``doctest`` module directly on the file:

.. code:: shell

    $ python -m doctest pyddt/src/pyddt/util/param.py

Or to run all the tests in the ``pyddt/tests/doctests/`` directory:

.. code:: shell

    for i in $(ls pyddt/tests/doctests/);
    do
        python -m doctest pyddt/tests/doctests/$i;
    done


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

===============================
Setting up with Vagrant
===============================
  
The Vagrant approach is not actively maintained, but there are some legacy files
in the `virtualmachines/` directory that would be a start. 

===============================
Setting up with Docker
===============================

See the quick start instructions on the main `README
<https://github.com/uaf-arctic-eco-modeling/dvm-dos-tem?tab=readme-ov-file#>`_. 
For a more comprehensive walkthrough, see the :ref:`Basic Model Setup and
Run <examples_and_tutorials/basic_model_run:Basic Model Setup and Run>` page.

===============================
Setting up with Ubuntu
===============================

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

