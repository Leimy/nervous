package main

import (
	"bytes"
	"crypto/ed25519"
	"testing"

	"golang.org/x/crypto/ssh"
)

func TestPinnedKeys(t *testing.T) {
	key, err := ssh.NewPublicKey(ed25519.PublicKey(bytes.Repeat([]byte{1}, ed25519.PublicKeySize)))
	if err != nil {
		t.Fatal(err)
	}
	line := string(ssh.MarshalAuthorizedKey(key))
	pins, err := pinnedKeys([]byte("# test peer\n\n" + line))
	if err != nil || len(pins) != 1 || !pins[string(key.Marshal())] {
		t.Fatalf("valid single pin: %v", err)
	}
	for _, input := range []string{"# empty\n", "invalid\n" + line, line + "invalid\n", "restrict " + line} {
		if _, err := pinnedKeys([]byte(input)); err == nil {
			t.Fatal("accepted an empty, malformed or option-bearing pin file")
		}
	}
}
