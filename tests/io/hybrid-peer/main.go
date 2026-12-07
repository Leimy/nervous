// nvssh-accept serves a pinned Nervous peer on a one-shot or inherited TCP connection.
// The caller supplies the service executable and its entire argument vector.
package main

import (
	"bytes"
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"os/exec"
	"time"

	"golang.org/x/crypto/ssh"
)

func read(path string) []byte {
	data, err := os.ReadFile(path)
	if err != nil {
		log.Fatal(err)
	}
	return data
}

// Each nonblank, noncomment line pins one public key for the configured user.
// Parse lines separately: ParseAuthorizedKey can skip malformed lines in a file.
func pinnedKeys(data []byte) (map[string]bool, error) {
	pins := make(map[string]bool)
	for i, line := range bytes.Split(data, []byte("\n")) {
		line = bytes.TrimSpace(line)
		if len(line) == 0 || line[0] == '#' {
			continue
		}
		key, _, options, rest, err := ssh.ParseAuthorizedKey(line)
		if err != nil || len(options) != 0 || len(rest) != 0 {
			return nil, fmt.Errorf("invalid peer public key on line %d", i+1)
		}
		pins[string(key.Marshal())] = true
	}
	if len(pins) == 0 {
		return nil, fmt.Errorf("empty peer key file")
	}
	return pins, nil
}

func main() {
	args := os.Args[1:]
	if len(args) < 5 || (args[0] != "-i" && len(args) < 6) {
		log.Fatal("usage: nvssh-accept address host-key peer-keys peer-user ready-file executable [arg ...]\n       nvssh-accept -i host-key peer-keys peer-user executable [arg ...]")
	}
	endpoint, hostKey, peerKeys, peerUser := args[0], args[1], args[2], args[3]
	command := args[4:]
	signer, err := ssh.ParsePrivateKey(read(hostKey))
	if err != nil {
		log.Fatal(err)
	}
	pins, err := pinnedKeys(read(peerKeys))
	if err != nil {
		log.Fatal(err)
	}
	config := &ssh.ServerConfig{
		Config:       ssh.Config{KeyExchanges: []string{ssh.KeyExchangeMLKEM768X25519}},
		MaxAuthTries: 3,
		PublicKeyCallback: func(c ssh.ConnMetadata, k ssh.PublicKey) (*ssh.Permissions, error) {
			if c.User() != peerUser || !pins[string(k.Marshal())] {
				log.Printf("rejected offered key=%s", ssh.FingerprintSHA256(k))
				return nil, fmt.Errorf("unknown peer")
			}
			return &ssh.Permissions{Extensions: map[string]string{"peer-key": ssh.FingerprintSHA256(k)}}, nil
		},
	}
	config.AddHostKey(signer)
	var raw net.Conn
	if endpoint == "-i" {
		// listen1 installs the accepted full-duplex TCP data file on fd 0 and 1.
		raw, err = net.FileConn(os.Stdin)
		if err != nil {
			log.Fatal(err)
		}
		os.Stdin.Close()
		os.Stdout.Close()
	} else {
		listener, err := net.Listen("tcp4", endpoint)
		if err != nil {
			log.Fatal(err)
		}
		if err = os.WriteFile(command[0], []byte(listener.Addr().String()+"\n"), 0600); err != nil {
			log.Fatal(err)
		}
		command = command[1:]
		raw, err = listener.Accept()
		listener.Close()
		if err != nil {
			log.Fatal(err)
		}
	}
	defer raw.Close()
	timer := time.AfterFunc(15*time.Second, func() { raw.Close() })
	conn, chans, reqs, err := ssh.NewServerConn(raw, config)
	if err != nil {
		log.Fatal(err)
	}
	defer conn.Close()
	negotiated := conn.Conn.(ssh.AlgorithmsConnMetadata).Algorithms()
	if negotiated.KeyExchange != ssh.KeyExchangeMLKEM768X25519 {
		log.Fatal("unexpected key exchange")
	}
	log.Printf("peer=%s kex=%s hostkey=%s key=%s", conn.User(), negotiated.KeyExchange, negotiated.HostKey, conn.Permissions.Extensions["peer-key"])
	go ssh.DiscardRequests(reqs)
	channel, ok := <-chans
	if !ok || channel.ChannelType() != "session" {
		log.Fatal("expected a session")
	}
	ch, requests, err := channel.Accept()
	if err != nil {
		log.Fatal(err)
	}
	defer ch.Close()
	go func() {
		for c := range chans {
			c.Reject(ssh.Prohibited, "one session")
		}
	}()
	for r := range requests {
		var msg struct{ Command string }
		if r.Type != "exec" || ssh.Unmarshal(r.Payload, &msg) != nil || msg.Command != "nervous" {
			r.Reply(false, nil)
			continue
		}
		if !timer.Stop() {
			log.Fatal("session setup expired")
		}
		cmd := exec.Command(command[0], command[1:]...)
		stdin, err := cmd.StdinPipe()
		if err != nil {
			log.Fatal(err)
		}
		cmd.Stdout = ch
		cmd.Stderr = os.Stderr
		if err = cmd.Start(); err != nil {
			log.Fatal(err)
		}
		go func() { io.Copy(stdin, ch); stdin.Close() }()
		r.Reply(true, nil)
		// Wait for disconnect or a forbidden second session request in parallel.
		go func() {
			ssh.DiscardRequests(requests)
			cmd.Process.Signal(os.Interrupt)
		}()
		err = cmd.Wait()
		var status struct{ Status uint32 }
		if err != nil {
			status.Status = 1
		}
		ch.SendRequest("exit-status", false, ssh.Marshal(status))
		ch.Close()
		if err != nil {
			log.Fatal(err)
		}
		return
	}
	log.Fatal("session closed before exec")
}
