import os
import shutil
import stat
import subprocess
import tempfile
import unittest

BIN_PATH = os.path.abspath(
    os.path.join(os.path.dirname(__file__), "..", "build", "bin", "sish")
)


class SishTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(BIN_PATH):
            raise RuntimeError(f"Binary not found at {BIN_PATH}. Build project first.")

    def run_sish(self, commands, env=None, cwd=None, timeout=5):
        if isinstance(commands, list):
            stdin_data = "\n".join(commands) + "\n"
        else:
            stdin_data = commands
        return subprocess.run(
            [BIN_PATH],
            input=stdin_data,
            text=True,
            capture_output=True,
            env=env,
            cwd=cwd,
            timeout=timeout,
        )

    def test_01_empty_and_eof(self):
        res = self.run_sish("")
        self.assertEqual(res.returncode, 0)
        self.assertEqual(res.stdout, "")

        res2 = self.run_sish("   \n\t  \n")
        self.assertEqual(res2.returncode, 0)
        self.assertEqual(res2.stdout, "")

    def test_02_absolute_path_and_args(self):
        echo_bin = shutil.which("echo") or "/bin/echo"
        res = self.run_sish([f"{echo_bin} hello world", "exit 0"])
        self.assertEqual(res.returncode, 0)
        self.assertEqual(res.stdout.strip(), "hello world")

    def test_03_extra_spaces_and_quotes(self):
        res = self.run_sish(
            [
                '   echo    one   "two | three"   four\\ five   ',
                "exit 0",
            ]
        )
        self.assertEqual(res.returncode, 0)
        self.assertEqual(res.stdout.strip(), "one two | three four five")

    def test_04_environment_forwarding(self):
        env = os.environ.copy()
        env["SISH_CUSTOM_ENV"] = "hello_from_env"
        res = self.run_sish(["printenv SISH_CUSTOM_ENV", "exit 0"], env=env)
        self.assertEqual(res.returncode, 0)
        self.assertEqual(res.stdout.strip(), "hello_from_env")

    def test_05_not_found_and_not_executable(self):
        res_127 = self.run_sish(["definitely_no_such_command_xyz"])
        self.assertEqual(res_127.returncode, 127)

        with tempfile.TemporaryDirectory() as tmp:
            script = os.path.join(tmp, "noexec.sh")
            with open(script, "w") as f:
                f.write("#!/bin/sh\necho nope\n")
            os.chmod(script, stat.S_IRUSR | stat.S_IWUSR)

            res_126 = self.run_sish([script])
            self.assertEqual(res_126.returncode, 126)

    def test_06_syntax_errors_do_not_exit_shell(self):
        res = self.run_sish(
            [
                "| echo bad",
                "echo &&",
                'echo "unclosed',
                "()",
                "echo bad )",
                "echo still_alive",
                "exit 0",
            ]
        )
        self.assertEqual(res.returncode, 0)
        self.assertEqual(res.stdout.strip(), "still_alive")

    def test_07_exit_codes(self):
        self.assertEqual(self.run_sish(["exit 42"]).returncode, 42)
        self.assertEqual(self.run_sish(["exit 21 ; exit 42"]).returncode, 21)
        self.assertEqual(self.run_sish(["false", "exit"]).returncode, 1)
        self.assertEqual(self.run_sish(["exit not_a_num"]).returncode, 2)

    def test_08_logical_operators_and_laziness(self):
        with tempfile.TemporaryDirectory() as tmp:
            should_not_exist = os.path.join(tmp, "skip.txt")
            res = self.run_sish(
                [
                    f"false && touch {should_not_exist}",
                    f"true || touch {should_not_exist}",
                    "true && echo yes",
                    "false || echo fallback",
                    "false ; echo after_semi",
                    "exit 0",
                ]
            )
            self.assertEqual(res.returncode, 0)
            self.assertFalse(os.path.exists(should_not_exist))
            self.assertEqual(
                res.stdout.strip().splitlines(),
                ["yes", "fallback", "after_semi"],
            )

    def test_09_long_operator_chains(self):
        res = self.run_sish(
            [
                "true && echo one && false",
                "false || false || echo recovered",
                "false ; echo two ; echo three",
                "exit 0",
            ]
        )
        self.assertEqual(res.returncode, 0)
        self.assertEqual(
            res.stdout.strip().splitlines(),
            ["one", "recovered", "two", "three"],
        )

    def test_10_background_nonblocking_and_no_zombie(self):
        py = shutil.which("python3") or "python3"
        res = self.run_sish(
            [
                f'{py} -c "import time; print(time.monotonic())"',
                "sleep 0.6 > /dev/null &",
                f'{py} -c "import time; print(time.monotonic())"',
                "exit 0",
            ]
        )
        self.assertEqual(res.returncode, 0)
        t1, t2 = [float(x) for x in res.stdout.strip().splitlines()]
        self.assertLess(t2 - t1, 0.3)

        res_reap = self.run_sish(
            [
                "true &",
                "sleep 0.1",
                "jobs",
                "exit 0",
            ]
        )
        self.assertEqual(res_reap.returncode, 0)
        self.assertEqual(res_reap.stdout.strip(), "")

    def test_11_pipelines(self):
        res = self.run_sish(
            [
                "printf '%s\\n' c a b | sort | head -n 2",
                "exit 0",
            ]
        )
        self.assertEqual(res.returncode, 0)
        self.assertEqual(res.stdout.strip().splitlines(), ["a", "b"])

    def test_12_redirects(self):
        with tempfile.TemporaryDirectory() as tmp:
            fpath = os.path.join(tmp, "data.txt")
            res = self.run_sish(
                [
                    f"echo first > {fpath}",
                    f"echo second >> {fpath}",
                    f"cat < {fpath} | grep second",
                    "exit 0",
                ]
            )
            self.assertEqual(res.returncode, 0)
            self.assertEqual(res.stdout.strip(), "second")

    def test_13_cd_and_subshell_isolation(self):
        with tempfile.TemporaryDirectory() as tmp:
            real_tmp = os.path.realpath(tmp)
            parent_dir = os.path.realpath(os.getcwd())
            res = self.run_sish(
                [
                    f"(cd {real_tmp} && pwd)",
                    "pwd",
                    f"cd {real_tmp}",
                    "pwd",
                    "exit 0",
                ]
            )
            self.assertEqual(res.returncode, 0)
            self.assertEqual(
                res.stdout.strip().splitlines(),
                [real_tmp, parent_dir, real_tmp],
            )

    def test_14_rlimit_nofile_and_fsize(self):
        py = shutil.which("python3") or "python3"
        res_nofile = self.run_sish(
            [
                "limit nofile 8",
                f"{py} -c \"fs=[open('/dev/null') for _ in range(12)]\" && echo FAIL || echo NOFILE_OK",
                "limit reset",
                f"{py} -c \"fs=[open('/dev/null') for _ in range(12)]; print('RESTORED')\"",
                "exit 0",
            ]
        )
        self.assertEqual(res_nofile.returncode, 0)
        self.assertEqual(
            res_nofile.stdout.strip().splitlines(),
            ["NOFILE_OK", "RESTORED"],
        )

        with tempfile.TemporaryDirectory() as tmp:
            big_file = os.path.join(tmp, "big.bin")
            res_fsize = self.run_sish(
                [
                    "limit fsize 32",
                    f"{py} -c \"f = open('{big_file}', 'wb'); f.write(b'x'*1024); f.flush()\" && echo FAIL || echo FSIZE_OK",
                    "limit reset",
                    "exit 0",
                ]
            )
            self.assertEqual(res_fsize.returncode, 0)
            self.assertEqual(res_fsize.stdout.strip(), "FSIZE_OK")


if __name__ == "__main__":
    unittest.main()
