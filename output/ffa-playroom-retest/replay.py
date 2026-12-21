"""From the project root, pass a fresh directory for raw server logs."""
import concurrent.futures
from pathlib import Path
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/balance'))
import run

def main():
    output = Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=False)
    tests = [row for row in run.study() if row[0] == 'playroom' and not row[-1]]
    # Run the longest series and the perk comparisons first.
    tests.sort(key=lambda row: ['stock','perks','check','builds','tracks','ults'].index(row[1]))
    with tempfile.TemporaryDirectory(prefix='pp-retest-') as tmp:
        base = run.build(Path(tmp))
        with concurrent.futures.ThreadPoolExecutor(5) as pool:
            jobs = [pool.submit(run.play, base, output, *params) for params in tests]
            for job in concurrent.futures.as_completed(jobs):
                job.result()

if __name__ == '__main__':
    main()
