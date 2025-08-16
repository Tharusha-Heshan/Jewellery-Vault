const http = require('http');

const data = JSON.stringify({
  boxCount: 0
});

const options = {
  hostname: '10.181.15.60', // Replace with your server IP
  port: 3000,
  path: '/api/belt',
  method: 'POST',
  headers: {
    'Content-Type': 'application/json',
    'Content-Length': data.length
  }
};

const req = http.request(options, res => {
  console.log(`Status Code: ${res.statusCode}`);
  res.on('data', d => process.stdout.write(d));
});

req.on('error', error => {
  console.error('❌ Request Error:', error);
});

req.write(data);
req.end();
