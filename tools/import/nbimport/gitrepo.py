"""The little of git the importer needs: trees, blobs, object ids."""

import hashlib
import os
import subprocess

MODE_FILE = '100644'
MODE_EXEC = '100755'
MODE_LINK = '120000'


class GitError(Exception):
    pass


class Repo:
    """A git repository, driven through git's plumbing commands."""

    def __init__(self, path):
        self.path = path
        self.object_format = self.run(
            'rev-parse', '--show-object-format').strip()

    def run(self, *args, input=None, text=True):
        p = subprocess.run(['git', '-C', self.path] + list(args),
                           input=input, capture_output=True, text=text)
        if p.returncode != 0:
            err = p.stderr if text else p.stderr.decode(errors='replace')
            raise GitError('git %s: %s' % (' '.join(args), err.strip()))
        return p.stdout

    def toplevel(self):
        return self.run('rev-parse', '--show-toplevel').strip()

    def rev(self, name):
        """The object id NAME names, or None."""
        p = subprocess.run(['git', '-C', self.path, 'rev-parse', '--verify',
                            '--quiet', name], capture_output=True, text=True)
        return p.stdout.strip() if p.returncode == 0 else None

    def ls_tree(self, rev, path):
        """Every blob under PATH in REV, recursively, as a list of
        (mode, oid, path) with paths relative to PATH.  PATH may name a
        single file, or be '.', the whole tree.  Submodules are an error: an import is files."""
        only = [] if path == '.' else ['--', path]
        out = self.run('ls-tree', '-r', '-z', '--full-tree', rev, *only)
        entries = []
        for rec in out.split('\0'):
            if not rec:
                continue
            meta, name = rec.split('\t', 1)
            mode, kind, oid = meta.split()
            if kind != 'blob':
                raise GitError('%s:%s is a %s, not a file' % (rev, name, kind))
            if path == '.':
                rel = name
            elif name == path:
                rel = os.path.basename(path)
            elif name.startswith(path.rstrip('/') + '/'):
                rel = name[len(path.rstrip('/')) + 1:]
            else:
                continue
            entries.append((mode, oid, rel))
        if not entries:
            raise GitError('%s has no %s' % (rev, path))
        return entries

    def cat_blobs(self, oids):
        """Yield (oid, contents) for each blob, in order, through one
        `git cat-file --batch'."""
        p = subprocess.Popen(['git', '-C', self.path, 'cat-file', '--batch'],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        stdin, stdout = p.stdin, p.stdout
        assert stdin is not None and stdout is not None
        try:
            for oid in oids:
                stdin.write(oid.encode() + b'\n')
                stdin.flush()
                header = stdout.readline().split()
                if len(header) != 3 or header[1] != b'blob':
                    raise GitError('cat-file %s: %r' % (oid, header))
                size = int(header[2])
                data = stdout.read(size)
                stdout.read(1)
                yield oid, data
        finally:
            stdin.close()
            stdout.close()
            p.wait()

    def blob_id(self, data):
        """The object id git gives a blob with DATA, computed here."""
        h = hashlib.new('sha256' if self.object_format == 'sha256'
                        else 'sha1')
        h.update(b'blob %d\0' % len(data))
        h.update(data)
        return h.hexdigest()


def worktree_entry(path):
    """(mode, contents) of a file in a work tree, as git would store it."""
    if os.path.islink(path):
        return MODE_LINK, os.fsencode(os.readlink(path))
    with open(path, 'rb') as f:
        data = f.read()
    return (MODE_EXEC if os.stat(path).st_mode & 0o100 else MODE_FILE), data
