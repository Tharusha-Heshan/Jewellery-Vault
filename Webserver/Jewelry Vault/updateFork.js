const http = require('http');

const data = JSON.stringify({
  name: "Sample Box",
  address: "123 Example St",
  stored: "2025-08-01",
  ship: "2025-08-10",
  slot: 1,
  carrying: true,
  operation: "store"
});

const options = {
  hostname: '192.168.8.171', // Your server IP
  port: 3000,
  path: '/api/fork',
  method: 'POST',
  headers: {
    'Content-Type': 'application/json',
    'Content-Length': Buffer.byteLength(data)
  }
};

const req = http.request(options, res => {
  console.log(`Status Code: ${res.statusCode}`);
  
  res.on('data', d => {
    process.stdout.write('\nResponse: ');
    process.stdout.write(d);
  });
});

req.on('error', error => console.error('❌ Error:', error));

req.write(data);
req.end();
