import subprocess
opts = ['erl', '+S', '1:1', '-noshell', '-eval']
with subprocess.Popen(opts+['prime_bench:server(),halt().'], stdout=subprocess.PIPE,text=True) as server:
    try:
        port = int(server.stdout.readline())
        subprocess.run(opts+[f'prime_bench:client({port}),halt().'],check=True,timeout=60)
        if server.wait(timeout=10) != 0:
            raise RuntimeError('worker failed')
    finally:
        if server.poll() is None:
            server.terminate()
