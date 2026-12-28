"""The pristine tree: importing an upstream tag into dist/, and checking
that dist/ still is that tag.

An import is one commit on the project's vendor branch that replaces
dist/ and changes nothing else.  It is written with `git fast-import',
straight into the repository's objects: the work tree, the index and the
checked-out branch are not touched, so an import can be made from a tree
with work in progress.  Every file is the upstream blob byte for byte,
so its object id is upstream's.
"""

import os
import subprocess

from .gitrepo import GitError, MODE_EXEC, MODE_FILE, MODE_LINK, worktree_entry


def excluded(path, exclude):
    """Whether upstream PATH is, or is under, one of EXCLUDE."""
    return any(path == e or path.startswith(e.rstrip('/') + '/')
               for e in exclude)


def upstream_entries(src, commit, paths, exclude=()):
    """{dist path: (mode, oid)} for the mapped upstream paths at COMMIT,
    leaving out the upstream paths EXCLUDE (and what is under them)."""
    entries = {}
    for up, local in paths:
        whole = up == '.'
        single = not whole and src.run(
            'cat-file', '-t', commit + ':' + up).strip() == 'blob'
        for mode, oid, rel in src.ls_tree(commit, up):
            if not single and excluded(
                    rel if whole else up.rstrip('/') + '/' + rel, exclude):
                continue
            if mode not in (MODE_FILE, MODE_EXEC, MODE_LINK):
                raise GitError('%s: unexpected mode %s' % (up, mode))
            if single:
                name = local
            else:
                name = rel if local == '.' else local.rstrip('/') + '/' + rel
            if name in entries:
                raise GitError('%s is mapped twice' % name)
            entries[name] = (mode, oid)
    return entries


def tree_entries(repo, rev, path):
    """{path relative to PATH: (mode, oid)} for REV:PATH in REPO."""
    return {rel: (mode, oid) for mode, oid, rel in repo.ls_tree(rev, path)}


def worktree_entries(repo, directory):
    """{path relative to DIRECTORY: (mode, oid)} for the files there."""
    entries = {}
    for root, dirs, files in os.walk(directory):
        dirs.sort()
        for d in list(dirs):
            if os.path.islink(os.path.join(root, d)):
                files.append(d)
                dirs.remove(d)
        for f in sorted(files):
            full = os.path.join(root, f)
            mode, data = worktree_entry(full)
            rel = os.path.relpath(full, directory).replace(os.sep, '/')
            entries[rel] = (mode, repo.blob_id(data))
    return entries


def compare(expected, actual):
    """Lines describing how ACTUAL differs from EXPECTED; empty if equal."""
    out = []
    for name in sorted(set(expected) | set(actual)):
        e, a = expected.get(name), actual.get(name)
        if e == a:
            continue
        if a is None:
            out.append('missing\t' + name)
        elif e is None:
            out.append('extra\t' + name)
        elif e[1] != a[1]:
            out.append('changed\t' + name)
        else:
            out.append('mode %s, not %s\t%s' % (a[0], e[0], name))
    return out


def import_tag(project, repo, src, tag, branch=None, tag_name=None,
               message=None):
    """Commit upstream TAG of source repository SRC as dist/ on the vendor
    branch of REPO and tag the commit.  Returns (commit, upstream id)."""
    branch = branch or project.branch
    tag_name = tag_name or project.tag_name(tag)
    upstream = src.rev(tag + '^{commit}')
    if upstream is None:
        raise GitError('%s has no %s' % (src.path, tag))
    tip = repo.rev('refs/heads/' + branch)
    if tip is None:
        raise GitError('no branch %s; create it at the commit the first '
                       'import should follow' % branch)
    if repo.rev('refs/tags/' + tag_name) is not None:
        raise GitError('tag %s exists' % tag_name)
    if src.object_format != repo.object_format:
        raise GitError('object formats differ: %s, %s'
                       % (src.object_format, repo.object_format))

    top = repo.toplevel()
    dist = os.path.relpath(project.dist_dir, top).replace(os.sep, '/')
    entries = upstream_entries(src, upstream, project.paths, project.exclude)
    if message is None:
        message = ('Import %s %s (commit %s) as pristine source.\n'
                   % (project.title, tag, upstream[:12]))
    ident = repo.run('var', 'GIT_COMMITTER_IDENT').strip()

    fi = subprocess.Popen(['git', '-C', top, 'fast-import', '--quiet',
                           '--done'], stdin=subprocess.PIPE)
    out = fi.stdin
    assert out is not None

    def put(s):
        out.write(s.encode() if isinstance(s, str) else s)

    msg = message.encode()
    put('commit refs/heads/%s\ncommitter %s\ndata %d\n'
        % (branch, ident, len(msg)))
    put(msg)
    put('\nfrom %s\nD %s\n' % (tip, dist))
    names = sorted(entries)
    blobs = src.cat_blobs(entries[n][1] for n in names)
    for name, (oid, data) in zip(names, blobs):
        if src.blob_id(data) != oid:
            raise GitError('%s: content does not hash to %s' % (name, oid))
        put('M %s inline %s/%s\ndata %d\n'
            % (entries[name][0], dist, name, len(data)))
        put(data)
        put('\n')
    put('done\n')
    out.close()
    if fi.wait() != 0:
        raise GitError('git fast-import failed')

    commit = repo.rev('refs/heads/' + branch)
    imported = tree_entries(repo, commit, dist)
    if imported != entries:
        raise GitError('the import commit %s does not hold upstream %s'
                       % (commit, tag))
    repo.run('tag', tag_name, commit)
    return commit, upstream


def verify(project, repo, src=None, rev=None):
    """Differences between dist/ in the work tree and the import: the
    vendor tag (or REV) in REPO, or, with SRC, the upstream commit
    itself.  An empty list means dist/ is pristine."""
    actual = worktree_entries(repo, project.dist_dir)
    if src is not None:
        commit = project.commit or project.tag
        expected = upstream_entries(src, commit, project.paths,
                                    project.exclude)
    else:
        top = repo.toplevel()
        dist = os.path.relpath(project.dist_dir, top).replace(os.sep, '/')
        rev = rev or 'refs/tags/' + project.tag_name()
        expected = tree_entries(repo, rev, dist)
    return compare(expected, actual)
