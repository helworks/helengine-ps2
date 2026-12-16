import code_server as code


class Guest:
    """Represent a frozen PCSX2 endpoint for the stdio test without launching a guest."""
    def __init__(self,label,value):
        """Assign a distinct generation and initialize the memory read count."""
        self.generation = 'generation-'+label
        self.value = value
        self.reads = 0

    def status(self):
        """Return the raw PCSX2 clock after two completed steps."""
        return dict(frame=2,state='frozen',runtime_instance=dict(launch_id=self.generation))

    def read(self,address,length):
        """Check the absolute result address and return its little-endian guest's HUD bytes."""
        raw = f'RESULT {self.value}\0'.encode()
        code.require((address,length)==(0x10,len(raw)),'wrong result read')
        self.reads += 1
        return raw
