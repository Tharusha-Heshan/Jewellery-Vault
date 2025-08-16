// Load and render boxes from backend
async function loadBoxes() {
  try {
    const response = await fetch('/api/boxes');
    if (!response.ok) throw new Error('Failed to fetch boxes');
    const boxes = await response.json();

    const grid = document.getElementById('inventoryGrid');
    grid.innerHTML = '';

    boxes.forEach(box => {
      const div = document.createElement('div');
      div.className = 'box';
      div.style.border = '1px solid #ccc';
      div.style.padding = '10px';
      div.style.margin = '8px 0';
      div.style.borderRadius = '6px';

      div.innerHTML = `
        <strong>${box.name}</strong><br>
        Address: ${box.address}<br>
        Stored: ${new Date(box.stored).toLocaleDateString()}<br>
        Ship: ${new Date(box.ship).toLocaleDateString()}<br>
        <button onclick="deleteBox('${box._id}')">Delete</button>
      `;

      grid.appendChild(div);
    });

    document.getElementById('inventoryCount').textContent = boxes.length;
  } catch (error) {
    console.error('Error loading boxes:', error);
  }
}

// Delete box by ID
async function deleteBox(id) {
  try {
    const response = await fetch(`/api/boxes/${id}`, {
      method: 'DELETE',
    });

    if (!response.ok) throw new Error('Failed to delete box');

    await loadBoxes();
  } catch (error) {
    console.error('Error deleting box:', error);
  }
}

// Handle Add Box form submission
document.getElementById('boxForm').addEventListener('submit', async (e) => {
  e.preventDefault();

  const form = e.target;
  const formData = new FormData(form);

  const data = {
    name: formData.get('name'),
    address: formData.get('address'),
    stored: new Date(formData.get('stored')).toISOString(),
    ship: new Date(formData.get('ship')).toISOString(),
  };

  try {
    const response = await fetch('/api/boxes', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(data),
    });

    if (!response.ok) {
      const err = await response.json();
      alert(`Error adding box: ${err.error || 'Unknown error'}`);
      return;
    }

    form.reset();
    await loadBoxes();
  } catch (error) {
    console.error('Error adding box:', error);
    alert('Box save failed. Check console.');
  }
});

// Initial load
loadBoxes();